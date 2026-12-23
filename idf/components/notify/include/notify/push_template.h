/**
 * @file push_template.h
 * @brief 自定义推送模板纯 C 渲染接口（无硬件/RTOS 依赖，可在宿主机单测）。
 */
#pragma once

#include <stddef.h>

#include "core/sbuf.h"

typedef struct {
    const char *sender;
    const char *message;
    const char *timestamp;
    const char *self_phone;
    const char *device_url;
} push_template_vars_t;

/**
 * 将 IPv4 字符串格式化为 "http://<ip>"；
 * ip 为 NULL、空串或 "0.0.0.0" 时输出空串 ""。
 */
void push_template_format_device_url(char *out, size_t cap, const char *ip);

/**
 * 渲染自定义推送请求体模板：
 * 支持 {sender}、{message}、{timestamp}、{self_phone}、{phone}（{self_phone} 别名）、{deviceUrl}。
 * 所有变量值均经过 JSON 字符串安全转义后写入 out；NULL 视为空串。
 */
void push_template_render(sbuf_t *out, const char *tpl, const push_template_vars_t *vars);
