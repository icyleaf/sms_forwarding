#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/config.h"
#include "core/log.h"
#include "core/rules.h"
#include "core/sbuf.h"
#include "core/util.h"
#include "modem/modem.h"
#include "modem/pdu.h"
#include "web_internal.h"

/* 网页发短信 + PDU 解码诊断。 */
/* ---- 发送短信 ---- */
static const char SEND_RESULT_TMPL[] =
    "<!DOCTYPE html><html><head><meta charset=\"UTF-8\">"
    "<meta http-equiv=\"refresh\" content=\"3;url=/sms\"><title>发送结果</title>"
    "<style>body{font-family:Arial,sans-serif;text-align:center;padding-top:100px;background:#f5f5f5}"
    ".result{padding:20px;border-radius:10px;display:inline-block}"
    ".success{background:#4CAF50;color:#fff}.error{background:#f44336;color:#fff}"
    "</style></head><body><div class=\"result %CLASS%\"><h2>%ICON% %MSG%</h2>"
    "<p>3秒后返回发送页面...</p></div></body></html>";

static void send_result_page(sbuf_t *out, bool ok, const char *msg)
{
    /* 简易模板替换 */
    const char *p = SEND_RESULT_TMPL;
    while (*p) {
        if (strncmp(p, "%CLASS%", 7) == 0) {
            sbuf_append(out, ok ? "success" : "error");
            p += 7;
        } else if (strncmp(p, "%ICON%", 6) == 0) {
            sbuf_append(out, ok ? "✅" : "❌");
            p += 6;
        } else if (strncmp(p, "%MSG%", 5) == 0) {
            sbuf_append(out, msg);
            p += 5;
        } else {
            sbuf_append_char(out, *p++);
        }
    }
}

static void sendsms_async(web_async_ctx_t *ctx, sbuf_t *out, const char **ctype)
{
    log_line("网页端发送短信请求");
    log_line("目标号码: %s", ctx->arg1);
    log_line("短信内容: %s", ctx->arg2);
    bool ok = modem_send_sms(ctx->arg1, ctx->arg2, 30000);
    if (util_equals(ctx->arg3, "json")) {
        *ctype = "application/json; charset=utf-8";
        if (ok) {
            web_json_ok(out, "短信已发送");
        } else {
            web_json_fail(out, "发送失败：请检查模组状态，或内容是否超过单条长度（70 个汉字）");
        }
        return;
    }
    *ctype = "text/html; charset=utf-8";
    send_result_page(out, ok, ok ? "短信发送成功！"
                                  : "短信发送失败：请检查模组状态，或内容是否超过单条长度（70 个汉字）");
}

esp_err_t handler_sendsms(httpd_req_t *req)
{
    if (!web_require_auth(req)) {
        return ESP_OK;
    }
    char *body = web_read_body(req);
    char phone[32] = {0};
    char content[1024] = {0};
    if (body) {
        web_form_get(body, "phone", phone, sizeof(phone));
        web_form_get(body, "content", content, sizeof(content));
        free(body);
    }
    util_trim(phone);
    util_trim(content);
    if (!phone[0] || !content[0]) {
        sbuf_t out;
        sbuf_init(&out);
        send_result_page(&out, false, phone[0] ? "错误：请输入短信内容" : "错误：请输入目标号码");
        web_send_html_redirect(req, sbuf_cstr(&out));
        sbuf_free(&out);
        return ESP_OK;
    }
    char json_flag[8] = {0};
    bool want_json = web_query_get(req, "json", json_flag, sizeof(json_flag)) &&
                     strcmp(json_flag, "1") == 0;
    /* 组 PDU + 走 AT 发短信，栈留宽一点 */
    web_spawn_async3_ex(req, sendsms_async, phone, content, want_json ? "json" : "", 10240);
    return ESP_OK;
}


/* ---- PDU 解码诊断（便于验证协议实现，返回解析后的字段）---- */
static void decode_async(web_async_ctx_t *ctx, sbuf_t *out, const char **ctype)
{
    *ctype = "application/json; charset=utf-8";
    sms_deliver_t *msg = calloc(1, sizeof(*msg));
    if (!msg) {
        web_json_fail(out, "内存不足");
        return;
    }
    if (!pdu_decode_deliver(ctx->arg1, msg)) {
        web_json_fail(out, "PDU 解析失败");
        free(msg);
        return;
    }
    sbuf_t text;
    sbuf_init(&text);
    util_json_escape(&text, msg->text);
    sbuf_t sender;
    sbuf_init(&sender);
    util_json_escape(&sender, msg->sender);
    sbuf_printf(out,
                "{\"success\":true,\"sender\":\"%s\",\"timestamp\":\"%s\",\"text\":\"%s\","
                "\"dcs\":%d,\"concat\":{\"ref\":%d,\"part\":%d,\"total\":%d}}",
                sbuf_cstr(&sender), msg->timestamp, sbuf_cstr(&text), msg->dcs,
                msg->concat_ref, msg->concat_part, msg->concat_total);
    sbuf_free(&text);
    sbuf_free(&sender);
    free(msg);
}

esp_err_t handler_decode(httpd_req_t *req)
{
    if (!web_require_auth(req)) {
        return ESP_OK;
    }
    char pdu[512] = {0};
    web_query_get(req, "pdu", pdu, sizeof(pdu));
    web_spawn_async(req, decode_async, pdu, "");
    return ESP_OK;
}

/* ---- 转发规则在线测试（只读模拟求值，不触发推送、不写业务日志、不改配置） ---- */
static bool rule_test_target_avail(int8_t target, void *ctx)
{
    return config_rule_target_available((const app_config_t *)ctx, target);
}

static void format_target_label(const app_config_t *cfg, int8_t target, char *out, size_t cap)
{
    if (target == RULE_TARGET_ALL) {
        snprintf(out, cap, "全部启用通道 + 邮件通道");
    } else if (target == RULE_TARGET_EMAIL) {
        snprintf(out, cap, "仅邮件通道");
    } else if (target >= 0 && target < cfg->channel_count) {
        if (cfg->channels[target].name[0]) {
            snprintf(out, cap, "通道 %d · %s", (int)target + 1, cfg->channels[target].name);
        } else {
            snprintf(out, cap, "通道 %d", (int)target + 1);
        }
    } else {
        snprintf(out, cap, "未知目标");
    }
}

esp_err_t handler_rule_test(httpd_req_t *req)
{
    if (!web_require_auth(req)) {
        return ESP_OK;
    }
    char *body = web_read_body(req);
    char sender[64] = {0};
    char text[512] = {0};
    if (body) {
        web_form_get(body, "sender", sender, sizeof(sender));
        web_form_get(body, "text", text, sizeof(text));
        free(body);
    }
    util_trim(sender);
    util_trim(text);
    if (!sender[0] && !text[0]) {
        web_send_json(req, false, "请输入模拟发送者或短信内容");
        return ESP_OK;
    }

    sbuf_t out;
    sbuf_init(&out);

    if (sender[0] && config_sender_blocked(sender)) {
        sbuf_append(&out,
                    "{\"success\":true,\"blocked\":true,\"matched\":false,\"rule_index\":-1,"
                    "\"rule_name\":\"\",\"action\":1,\"action_label\":\"黑名单拦截\","
                    "\"target\":-2,\"target_label\":\"不转发\",\"target_fell_back\":false}");
    } else {
        app_config_t *cfg = config_lock();
        rule_decision_t d = rules_evaluate(cfg->rules, FORWARD_RULE_MAX, cfg->rule_fallback_action,
                                           cfg->rule_fallback_target, cfg->channel_count, sender,
                                           text, rule_test_target_avail, cfg);
        char rule_name[FORWARD_RULE_NAME_LEN] = {0};
        if (d.rule_index >= 0) {
            snprintf(rule_name, sizeof(rule_name), "%s", cfg->rules[d.rule_index].name);
        }
        char tgt_label[64] = {0};
        if (d.action == RULE_ACTION_FORWARD) {
            format_target_label(cfg, d.target, tgt_label, sizeof(tgt_label));
        } else {
            snprintf(tgt_label, sizeof(tgt_label), "不转发");
        }
        config_unlock();

        sbuf_t esc_name, esc_act, esc_tgt;
        sbuf_init(&esc_name);
        sbuf_init(&esc_act);
        sbuf_init(&esc_tgt);
        util_json_escape(&esc_name, rule_name);
        util_json_escape(&esc_act, rules_action_label(d.action));
        util_json_escape(&esc_tgt, tgt_label);

        sbuf_printf(&out,
                    "{\"success\":true,\"blocked\":false,\"matched\":%s,\"rule_index\":%d,"
                    "\"rule_name\":\"%s\",\"action\":%u,\"action_label\":\"%s\","
                    "\"target\":%d,\"target_label\":\"%s\",\"target_fell_back\":%s}",
                    d.rule_index >= 0 ? "true" : "false", d.rule_index, sbuf_cstr(&esc_name),
                    (unsigned)d.action, sbuf_cstr(&esc_act), (int)d.target, sbuf_cstr(&esc_tgt),
                    d.target_fell_back ? "true" : "false");

        sbuf_free(&esc_name);
        sbuf_free(&esc_act);
        sbuf_free(&esc_tgt);
    }

    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_send(req, sbuf_cstr(&out), out.len);
    sbuf_free(&out);
    return ESP_OK;
}
