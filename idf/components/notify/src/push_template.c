#include "notify/push_template.h"

#include <stdbool.h>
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

    const char *sender = (vars && vars->sender) ? vars->sender : "";
    const char *message = (vars && vars->message) ? vars->message : "";
    const char *timestamp = (vars && vars->timestamp) ? vars->timestamp : "";
    const char *self_phone = (vars && vars->self_phone) ? vars->self_phone : "";
    const char *device_url = (vars && vars->device_url) ? vars->device_url : "";

    const struct {
        const char *key;
        size_t len;
        const char *val;
    } map[] = {
        { "{sender}",     sizeof("{sender}") - 1,     sender     },
        { "{message}",    sizeof("{message}") - 1,    message    },
        { "{timestamp}",  sizeof("{timestamp}") - 1,  timestamp  },
        { "{self_phone}", sizeof("{self_phone}") - 1, self_phone },
        { "{phone}",      sizeof("{phone}") - 1,      self_phone },
        { "{deviceUrl}",  sizeof("{deviceUrl}") - 1,  device_url },
    };

    const char *p = tpl;
    while (*p) {
        bool matched = false;
        if (*p == '{') {
            for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
                if (strncmp(p, map[i].key, map[i].len) == 0) {
                    sbuf_append_json_escaped(out, map[i].val);
                    p += map[i].len;
                    matched = true;
                    break;
                }
            }
        }
        if (!matched) {
            sbuf_append_char(out, *p++);
        }
    }
}
