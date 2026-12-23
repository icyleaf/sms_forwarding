#include "notify/push_template.h"

#include <stdio.h>
#include <string.h>

void push_template_format_device_url(char *out, size_t cap, const char *ip)
{
    if (!out || cap == 0) {
        return;
    }
    if (!ip || !ip[0] || strcmp(ip, "0.0.0.0") == 0) {
        out[0] = '\0';
        return;
    }
    snprintf(out, cap, "http://%s", ip);
}

void push_template_render(sbuf_t *out, const char *tpl, const push_template_vars_t *vars)
{
    if (!out || !tpl) {
        return;
    }

    sbuf_t s_sender, s_msg, s_time, s_phone, s_url;
    sbuf_init(&s_sender);
    sbuf_init(&s_msg);
    sbuf_init(&s_time);
    sbuf_init(&s_phone);
    sbuf_init(&s_url);

    if (vars) {
        sbuf_append_json_escaped(&s_sender, vars->sender ? vars->sender : "");
        sbuf_append_json_escaped(&s_msg, vars->message ? vars->message : "");
        sbuf_append_json_escaped(&s_time, vars->timestamp ? vars->timestamp : "");
        sbuf_append_json_escaped(&s_phone, vars->self_phone ? vars->self_phone : "");
        sbuf_append_json_escaped(&s_url, vars->device_url ? vars->device_url : "");
    }

    const char *p = tpl;
    while (*p) {
        if (strncmp(p, "{sender}", 8) == 0) {
            sbuf_append(out, sbuf_cstr(&s_sender));
            p += 8;
        } else if (strncmp(p, "{message}", 9) == 0) {
            sbuf_append(out, sbuf_cstr(&s_msg));
            p += 9;
        } else if (strncmp(p, "{timestamp}", 11) == 0) {
            sbuf_append(out, sbuf_cstr(&s_time));
            p += 11;
        } else if (strncmp(p, "{self_phone}", 12) == 0) {
            sbuf_append(out, sbuf_cstr(&s_phone));
            p += 12;
        } else if (strncmp(p, "{phone}", 7) == 0) {
            sbuf_append(out, sbuf_cstr(&s_phone));
            p += 7;
        } else if (strncmp(p, "{deviceUrl}", 11) == 0) {
            sbuf_append(out, sbuf_cstr(&s_url));
            p += 11;
        } else {
            sbuf_append_char(out, *p++);
        }
    }

    sbuf_free(&s_sender);
    sbuf_free(&s_msg);
    sbuf_free(&s_time);
    sbuf_free(&s_phone);
    sbuf_free(&s_url);
}
