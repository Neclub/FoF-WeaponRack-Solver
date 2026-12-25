#include "discord.h"
#include "update.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void expect(int cond, const char *msg) {
    if (!cond) {
        printf("FAIL: %s\n", msg);
        failures++;
    } else {
        printf("ok: %s\n", msg);
    }
}

static void check_newer(const char *cur, const char *latest, int want) {
    char msg[128];
    int got = update_is_newer(cur, latest);
    snprintf(msg, sizeof(msg), "update_is_newer(%s, %s) == %d (got %d)", cur ? cur : "NULL",
             latest ? latest : "NULL", want, got);
    expect(got == want, msg);
}

static void check_url(const char *url, int want, const char *want_err) {
    char err[DISCORD_ERR_CAP];
    char msg[512];
    int got;
    strcpy(err, "stale");
    got = discord_validate_webhook_url(url, err, sizeof(err));
    snprintf(msg, sizeof(msg), "webhook \"%s\" -> %d (err \"%s\")", url ? url : "NULL", got, err);
    if (want) {
        expect(got == 1 && err[0] == 0, msg);
    } else {
        expect(got == 0 && err[0] != 0 && (!want_err || strcmp(err, want_err) == 0), msg);
    }
}

int main(void) {
    const char *ERR_EMPTY = "Enter a Discord webhook URL";
    const char *ERR_SCHEME = "Webhook URL must start with https://";
    const char *ERR_HOST = "Webhook host must be discord.com";
    const char *ERR_PATH = "Webhook path must be /api/webhooks/<id>/<token>";

    /* Identical */
    check_newer("1.2.0", "1.2.0", 0);
    check_newer("1.2.0", "v1.2.0", 0);
    check_newer("v1.2.0", "1.2.0", 0);
    /* Newer */
    check_newer("1.2.0", "1.2.1", 1);
    check_newer("1.2.0", "1.3.0", 1);
    check_newer("1.2.0", "2.0.0", 1);
    check_newer("1.2.0", "1.10.0", 1);
    check_newer("1.2.0", "v1.2.1", 1);
    /* Older */
    check_newer("1.2.0", "1.1.9", 0);
    check_newer("1.2.0", "0.9.9", 0);
    check_newer("1.10.0", "1.2.0", 0);
    /* Two-component tags */
    check_newer("1.2", "1.2.0", 0);
    check_newer("1.2", "1.2.1", 1);
    /* Malformed / empty */
    check_newer("1.2.0", "", 0);
    check_newer("", "1.2.0", 0);
    check_newer("1.2.0", NULL, 0);
    check_newer(NULL, "1.2.0", 0);
    check_newer("1.2.0", "abc", 0);
    check_newer("abc", "1.2.0", 0);

    /* Valid webhook URLs */
    check_url("https://discord.com/api/webhooks/123456789012345678/AbCdEf_123-xyz", 1, NULL);
    check_url("https://canary.discord.com/api/webhooks/123456789012345678/AbCdEf_123-xyz", 1, NULL);
    check_url("https://ptb.discord.com/api/webhooks/1/t", 1, NULL);
    check_url("https://discordapp.com/api/webhooks/123456789012345678/AbCdEf_123-xyz", 1, NULL);
    check_url("https://DISCORD.com/api/webhooks/123/tok", 1, NULL);
    check_url("https://discord.com/api/v10/webhooks/12345/tok?wait=true", 1, NULL);

    /* Invalid webhook URLs */
    check_url(NULL, 0, ERR_EMPTY);
    check_url("", 0, ERR_EMPTY);
    check_url("   \t ", 0, ERR_EMPTY);
    check_url("http://discord.com/api/webhooks/123/tok", 0, ERR_SCHEME);
    check_url("ftp://discord.com/api/webhooks/123/tok", 0, NULL);
    check_url("https://evil.com/api/webhooks/123/tok", 0, ERR_HOST);
    check_url("https://discord.com.evil.com/api/webhooks/123/tok", 0, ERR_HOST);
    check_url("https://discord.com/channels/123/456", 0, ERR_PATH);
    check_url("https://discord.com/api/webhooks/123/", 0, ERR_PATH);
    check_url("https://discord.com/api/webhooks/123", 0, ERR_PATH);
    check_url("https://discord.com/api/webhooks/notdigits/tok", 0, ERR_PATH);
    check_url("https://discord.com/api/v/webhooks/123/tok", 0, ERR_PATH);
    check_url("https://discord.com/api/webhooks//tok", 0, ERR_PATH);
    check_url("not a url", 0, NULL);

    /* Send rejects bad URLs before any network access */
    {
        char err[DISCORD_ERR_CAP];
        int got = discord_webhook_send("https://evil.com/api/webhooks/1/t", "hi", NULL, 0, err, sizeof(err));
        expect(got == 0 && strcmp(err, ERR_HOST) == 0, "discord_webhook_send validates URL first");
    }

    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("All tests passed.\n");
    return 0;
}
