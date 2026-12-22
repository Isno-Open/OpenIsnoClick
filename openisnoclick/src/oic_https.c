/* Un téléchargement HTTPS, morceau par morceau. GitHub répond par une redirection vers son stockage, à une adresse
 * d'un millier de caractères : c'est elle qui fixe la taille des tampons. */
#include <stdlib.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "oic_runtime.h"

#define HEADERS       2048
#define CHUNK         1024
#define REDIRECTS_MAX 4
#define TIMEOUT_MS    15000

static bool redirected(int status) { return status == 301 || status == 302 || status == 303 || status == 307 || status == 308; }

bool oic_https_get(const char *url, oic_sink_t sink, void *sink_ctx) {
    const esp_http_client_config_t config = { .url = url, .crt_bundle_attach = esp_crt_bundle_attach, .timeout_ms = TIMEOUT_MS,
                                              .buffer_size = HEADERS, .buffer_size_tx = HEADERS };
    esp_http_client_handle_t c = esp_http_client_init(&config);
    char *chunk = malloc(CHUNK);
    bool ok = c && chunk;
    int status = 0;
    for (int hop = 0; ok && hop <= REDIRECTS_MAX; hop++) {
        ok = esp_http_client_open(c, 0) == ESP_OK && esp_http_client_fetch_headers(c) >= 0;
        status = esp_http_client_get_status_code(c);
        if (!ok || !redirected(status)) break;
        ok = esp_http_client_set_redirection(c) == ESP_OK && esp_http_client_close(c) == ESP_OK;
    }
    ok = ok && status == 200;
    while (ok) {
        const int n = esp_http_client_read(c, chunk, CHUNK);
        if (n <= 0) { ok = n == 0 && esp_http_client_is_complete_data_received(c); break; }
        ok = sink(chunk, (size_t)n, sink_ctx);
    }
    if (!ok) ESP_LOGW("click", "téléchargement raté (HTTP %d) : %s", status, url);
    free(chunk);
    if (c) esp_http_client_cleanup(c);
    return ok;
}
