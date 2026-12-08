#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <pthread.h>
#include <pwd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <pulse/simple.h>
#include <pulse/error.h>

#define INPUT_DEV_DIR "/dev/input"

typedef struct {
    unsigned char *data;
    size_t size;
    pa_sample_spec ss;
    const char *path;
} sound_data;

typedef struct playback_request {
    const sound_data *snd;
    struct playback_request *next;
} playback_request;

typedef struct {
    pa_simple *stream;
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    playback_request *head;
    playback_request *tail;
    int stop;
} playback_queue;

static uint16_t read_le16(const unsigned char *p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t read_le32(const unsigned char *p) {
    return (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24));
}

static int load_wav(const char *path, sound_data *snd) {
    FILE *fp;
    unsigned char header[44];
    long file_size;
    uint16_t audio_format;
    uint16_t num_channels;
    uint32_t sample_rate;
    uint16_t bits_per_sample;
    uint32_t data_size;
    uint32_t data_offset = 44;

    memset(snd, 0, sizeof(*snd));
    snd->path = path;

    fp = fopen(path, "rb");
    if (!fp) {
        perror("fopen");
        return -1;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        perror("fseek");
        fclose(fp);
        return -1;
    }
    file_size = ftell(fp);
    rewind(fp);

    if (file_size < 44) {
        fprintf(stderr, "wav too small\n");
        fclose(fp);
        return -1;
    }

    if (fread(header, 1, 44, fp) != 44) {
        fprintf(stderr, "invalid wav header\n");
        fclose(fp);
        return -1;
    }

    if (memcmp(header, "RIFF", 4) != 0 || memcmp(header + 8, "WAVE", 4) != 0) {
        fprintf(stderr, "not a wav file\n");
        fclose(fp);
        return -1;
    }

    audio_format = read_le16(header + 20);
    num_channels = read_le16(header + 22);
    sample_rate = read_le32(header + 24);
    bits_per_sample = read_le16(header + 34);
    data_size = read_le32(header + 40);

    if (audio_format != 1) {
        fprintf(stderr, "only PCM wav is supported\n");
        fclose(fp);
        return -1;
    }

    if (bits_per_sample == 16) {
        snd->ss.format = PA_SAMPLE_S16LE;
    } else if (bits_per_sample == 8) {
        snd->ss.format = PA_SAMPLE_U8;
    } else {
        fprintf(stderr, "unsupported bits per sample: %u\n", bits_per_sample);
        fclose(fp);
        return -1;
    }

    snd->ss.channels = num_channels;
    snd->ss.rate = sample_rate;

    if (!pa_sample_spec_valid(&snd->ss)) {
        fprintf(stderr, "invalid sample spec\n");
        fclose(fp);
        return -1;
    }

    if (data_size > (uint32_t)(file_size - data_offset)) {
        data_size = (uint32_t)(file_size - data_offset);
    }

    snd->data = malloc(data_size);
    if (!snd->data) {
        fprintf(stderr, "out of memory\n");
        fclose(fp);
        return -1;
    }

    if (fseek(fp, data_offset, SEEK_SET) != 0) {
        perror("fseek");
        free(snd->data);
        fclose(fp);
        return -1;
    }

    if (fread(snd->data, 1, data_size, fp) != data_size) {
        fprintf(stderr, "failed to read wav data\n");
        free(snd->data);
        fclose(fp);
        return -1;
    }

    snd->size = data_size;
    fclose(fp);
    return 0;
}

static int play_sound_via_command(const char *path) {
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return -1;
    }

    if (pid == 0) {
        execlp("paplay", "paplay", path, NULL);
        execlp("pw-play", "pw-play", path, NULL);
        _exit(127);
    }

    waitpid(pid, NULL, 0);
    return 0;
}

static int play_sound(pa_simple *s, const sound_data *snd) {
    int error = 0;

    if (pa_simple_write(s, snd->data, snd->size, &error) < 0) {
        fprintf(stderr, "pa_simple_write() failed: %s\n", pa_strerror(error));
        if (snd->path) {
            return play_sound_via_command(snd->path);
        }
        return -1;
    }

    if (pa_simple_drain(s, &error) < 0) {
        fprintf(stderr, "pa_simple_drain() failed: %s\n", pa_strerror(error));
        if (snd->path) {
            return play_sound_via_command(snd->path);
        }
        return -1;
    }

    return 0;
}

static void playback_queue_init(playback_queue *q, pa_simple *stream) {
    memset(q, 0, sizeof(*q));
    q->stream = stream;
    pthread_mutex_init(&q->mutex, NULL);
    pthread_cond_init(&q->cond, NULL);
}

static void playback_queue_shutdown(playback_queue *q) {
    pthread_mutex_lock(&q->mutex);
    q->stop = 1;
    pthread_cond_broadcast(&q->cond);
    pthread_mutex_unlock(&q->mutex);
}

static void playback_queue_cleanup(playback_queue *q) {
    playback_request *req;

    while ((req = q->head) != NULL) {
        q->head = req->next;
        free(req);
    }

    pthread_mutex_destroy(&q->mutex);
    pthread_cond_destroy(&q->cond);
}

static int playback_queue_push(playback_queue *q, const sound_data *snd) {
    playback_request *req = malloc(sizeof(*req));
    if (!req) {
        return -1;
    }

    req->snd = snd;
    req->next = NULL;

    pthread_mutex_lock(&q->mutex);
    if (q->tail) {
        q->tail->next = req;
    } else {
        q->head = req;
    }
    q->tail = req;
    pthread_cond_signal(&q->cond);
    pthread_mutex_unlock(&q->mutex);
    return 0;
}

static playback_request *playback_queue_pop(playback_queue *q) {
    playback_request *req;

    pthread_mutex_lock(&q->mutex);
    while (!q->stop && q->head == NULL) {
        pthread_cond_wait(&q->cond, &q->mutex);
    }
    if (q->stop && q->head == NULL) {
        pthread_mutex_unlock(&q->mutex);
        return NULL;
    }

    req = q->head;
    q->head = req->next;
    if (q->head == NULL) {
        q->tail = NULL;
    }
    pthread_mutex_unlock(&q->mutex);
    return req;
}

static void *playback_thread_main(void *arg) {
    playback_queue *q = arg;

    while (1) {
        playback_request *req = playback_queue_pop(q);
        if (!req) {
            break;
        }
        play_sound(q->stream, req->snd);
        free(req);
    }

    return NULL;
}

static const char *resolve_pulse_server(char *buffer, size_t buffer_size) {
    const char *pulse_server = getenv("PULSE_SERVER");
    const char *runtime_dir;
    const char *sudo_uid;
    const char *sudo_user;
    char *end = NULL;
    unsigned long uid;
    struct passwd *pw;

    if (pulse_server && *pulse_server) {
        return pulse_server;
    }

    runtime_dir = getenv("XDG_RUNTIME_DIR");
    if (runtime_dir && *runtime_dir) {
        snprintf(buffer, buffer_size, "%s/pulse/native", runtime_dir);
        return buffer;
    }

    sudo_uid = getenv("SUDO_UID");
    if (sudo_uid) {
        uid = strtoul(sudo_uid, &end, 10);
        if (sudo_uid != end && *end == '\0') {
            snprintf(buffer, buffer_size, "/run/user/%lu/pulse/native", uid);
            return buffer;
        }
    }

    sudo_user = getenv("SUDO_USER");
    if (sudo_user) {
        pw = getpwnam(sudo_user);
        if (pw) {
            snprintf(buffer, buffer_size, "/run/user/%u/pulse/native", pw->pw_uid);
            return buffer;
        }
    }

    return NULL;
}

static int device_has_key_events(int fd) {
    unsigned long bits[EV_MAX / (8 * sizeof(long)) + 1];
    char name[256];

    memset(bits, 0, sizeof(bits));
    if (ioctl(fd, EVIOCGBIT(0, sizeof(bits)), bits) < 0) {
        return 0;
    }

    if (!(bits[EV_KEY / (8 * sizeof(long))] & (1UL << (EV_KEY % (8 * sizeof(long)))))) {
        return 0;
    }

    if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) >= 0) {
        fprintf(stderr, "using input device: %s\n", name);
    }

    return 1;
}

static int open_key_input_devices(int fds[], size_t max_fds) {
    DIR *dir;
    struct dirent *ent;
    size_t count = 0;
    int saw_permission_error = 0;

    dir = opendir(INPUT_DEV_DIR);
    if (!dir) {
        perror("opendir");
        return -1;
    }

    while ((ent = readdir(dir)) != NULL) {
        char path[256];
        int fd;
        int path_len;

        if (strncmp(ent->d_name, "event", 5) != 0) {
            continue;
        }

        path_len = snprintf(path, sizeof(path), "%s/%s", INPUT_DEV_DIR, ent->d_name);
        if (path_len < 0 || path_len >= (int)sizeof(path)) {
            continue;
        }

        fd = open(path, O_RDONLY | O_NONBLOCK);
        if (fd < 0) {
            if (errno == EACCES || errno == EPERM) {
                fprintf(stderr, "found %s but permission denied; run with sudo or add yourself to the input group\n", path);
                saw_permission_error = 1;
            }
            continue;
        }

        if (device_has_key_events(fd)) {
            if (count < max_fds) {
                fds[count++] = fd;
            } else {
                close(fd);
                break;
            }
        } else {
            close(fd);
        }
    }

    closedir(dir);

    if (count == 0) {
        if (saw_permission_error) {
            return -2;
        }
        return -1;
    }

    return (int)count;
}

int main(int argc, char **argv) {
    sound_data snd;
    pa_simple *s = NULL;
    playback_queue queue;
    pthread_t playback_tid;
    int error = 0;
    int fds[64];
    int device_count;
    struct input_event ev;

    if (argc != 2) {
        fprintf(stderr, "usage: %s <input.wav>\n", argv[0]);
        return 1;
    }

    fprintf(stderr, "Note: this program needs access to /dev/input/event* and /run/user/$UID/pulse/native.\n");

    if (load_wav(argv[1], &snd) != 0) {
        return 1;
    }

    {
        char server_path[1024];
        const char *pulse_server = resolve_pulse_server(server_path, sizeof(server_path));

        if (pulse_server && *pulse_server) {
            s = pa_simple_new(pulse_server, "wav-player", PA_STREAM_PLAYBACK, NULL, "play", &snd.ss, NULL, NULL, &error);
        } else {
            s = pa_simple_new(NULL, "wav-player", PA_STREAM_PLAYBACK, NULL, "play", &snd.ss, NULL, NULL, &error);
        }
    }
    if (!s) {
        fprintf(stderr, "pa_simple_new() failed: %s\n", pa_strerror(error));
        free(snd.data);
        return 1;
    }

    playback_queue_init(&queue, s);
    if (pthread_create(&playback_tid, NULL, playback_thread_main, &queue) != 0) {
        fprintf(stderr, "pthread_create() failed\n");
        pa_simple_free(s);
        free(snd.data);
        return 1;
    }

    device_count = open_key_input_devices(fds, sizeof(fds) / sizeof(fds[0]));
    if (device_count < 0) {
        if (device_count == -2) {
            fprintf(stderr, "no accessible input device with key events was found; run with sudo or add yourself to the input group\n");
        } else {
            fprintf(stderr, "input device with key events not found\n");
        }
        pa_simple_free(s);
        free(snd.data);
        return 1;
    }

    fprintf(stderr, "listening for HID key input...\n");

    while (1) {
        struct pollfd pfds[64];
        size_t i;

        for (i = 0; i < (size_t)device_count; ++i) {
            pfds[i].fd = fds[i];
            pfds[i].events = POLLIN;
            pfds[i].revents = 0;
        }

        if (poll(pfds, (nfds_t)device_count, -1) < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("poll");
            break;
        }

        for (i = 0; i < (size_t)device_count; ++i) {
            if (!(pfds[i].revents & POLLIN)) {
                continue;
            }

            while (read(fds[i], &ev, sizeof(ev)) == sizeof(ev)) {
                if (ev.type == EV_KEY && ev.value == 1) {
                    fprintf(stderr, "key pressed: code=%u\n", ev.code);
                    if (playback_queue_push(&queue, &snd) != 0) {
                        fprintf(stderr, "failed to queue sound playback\n");
                    }
                }
            }
        }
    }

    for (size_t i = 0; i < (size_t)device_count; ++i) {
        close(fds[i]);
    }
    playback_queue_shutdown(&queue);
    pthread_join(playback_tid, NULL);
    playback_queue_cleanup(&queue);
    pa_simple_free(s);
    free(snd.data);
    return 0;
}