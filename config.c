/**
 * CryptoFlow - Configuration Parser
 */

#include "config.h"

void print_usage(const char *prog_name) {
    printf("╔══════════════════════════════════════════════════════════╗\n");
    printf("║         CryptoFlow - Parallel Encryption Pipeline       ║\n");
    printf("╚══════════════════════════════════════════════════════════╝\n");
    printf("\n");
    printf("Usage: %s [OPTIONS] -i <input_file>\n\n", prog_name);
    printf("Options:\n");
    printf("  -i <file>     Input file path (required)\n");
    printf("  -o <file>     Output file path (default: <input>.enc)\n");
    printf("  -k <key>      Encryption key (default: %s)\n", DEFAULT_KEY);
    printf("  -p <num>      Number of worker processes (default: %d)\n", DEFAULT_NUM_PROCESSES);
    printf("  -t <num>      Number of threads per worker (default: %d)\n", DEFAULT_NUM_THREADS);
    printf("  -c <size>     Chunk size in KB (default: %d)\n", DEFAULT_CHUNK_SIZE / 1024);
    printf("  -d            Decrypt mode (default: encrypt)\n");
    printf("  -b            Benchmark mode: run sequential then parallel\n");
    printf("  -P            Run Dining Philosophers demo\n");
    printf("  -B <chairs>   Run Sleeping Barber demo (default chairs: %d)\n", BARBER_CHAIRS);
    printf("  -v            Verbose output\n");
    printf("  -h            Show this help message\n");
    printf("\n");
    printf("Examples:\n");
    printf("  %s -i data.txt -p 4 -t 2\n", prog_name);
    printf("  %s -i data.txt.enc -d -o data_dec.txt\n", prog_name);
    printf("  %s -i bigfile.bin -b -p 8 -t 4\n", prog_name);
    printf("  %s -P\n", prog_name);
    printf("  %s -B 5\n", prog_name);
    printf("\n");
}

void parse_args(int argc, char *argv[], config_t *cfg) {
    cfg->num_processes   = DEFAULT_NUM_PROCESSES;
    cfg->num_threads     = DEFAULT_NUM_THREADS;
    cfg->chunk_size      = DEFAULT_CHUNK_SIZE;
    cfg->input_file[0]   = '\0';
    cfg->output_file[0]  = '\0';
    snprintf(cfg->key, sizeof(cfg->key), "%s", DEFAULT_KEY);
    cfg->operation       = 0;
    cfg->verbose         = 0;
    cfg->run_philosophers = 0;
    cfg->run_barber      = 0;
    cfg->barber_chairs   = BARBER_CHAIRS;

    int opt;
    while ((opt = getopt(argc, argv, "i:o:k:p:t:c:dbPB:vh")) != -1) {
        switch (opt) {
        case 'i':
            snprintf(cfg->input_file, sizeof(cfg->input_file), "%s", optarg);
            break;
        case 'o':
            snprintf(cfg->output_file, sizeof(cfg->output_file), "%s", optarg);
            break;
        case 'k':
            snprintf(cfg->key, sizeof(cfg->key), "%s", optarg);
            break;
        case 'p':
            cfg->num_processes = atoi(optarg);
            if (cfg->num_processes < 1 || cfg->num_processes > 32) {
                LOG_ERROR("Number of processes must be between 1 and 32");
                exit(EXIT_FAILURE);
            }
            break;
        case 't':
            cfg->num_threads = atoi(optarg);
            if (cfg->num_threads < 1 || cfg->num_threads > 32) {
                LOG_ERROR("Number of threads must be between 1 and 32");
                exit(EXIT_FAILURE);
            }
            break;
        case 'c':
            cfg->chunk_size = atoi(optarg) * 1024;
            if (cfg->chunk_size < 1024) {
                LOG_ERROR("Chunk size must be at least 1 KB");
                exit(EXIT_FAILURE);
            }
            break;
        case 'd':
            cfg->operation = 1;
            break;
        case 'b':
            cfg->operation = 2;
            break;
        case 'P':
            cfg->run_philosophers = 1;
            break;
        case 'B':
            cfg->run_barber = 1;
            cfg->barber_chairs = atoi(optarg);
            if (cfg->barber_chairs < 1 || cfg->barber_chairs > 20) {
                LOG_ERROR("Barber chairs must be between 1 and 20");
                exit(EXIT_FAILURE);
            }
            break;
        case 'v':
            cfg->verbose = 1;
            break;
        case 'h':
            print_usage(argv[0]);
            exit(EXIT_SUCCESS);
        default:
            print_usage(argv[0]);
            exit(EXIT_FAILURE);
        }
    }

    if (!cfg->run_philosophers && !cfg->run_barber) {
        if (cfg->input_file[0] == '\0') {
            LOG_ERROR("Input file is required. Use -i <file>");
            print_usage(argv[0]);
            exit(EXIT_FAILURE);
        }

        if (cfg->output_file[0] == '\0') {
            if (cfg->operation == 1) {
                snprintf(cfg->output_file, sizeof(cfg->output_file),
                         "%s", cfg->input_file);
                char *enc = strstr(cfg->output_file, ".enc");
                if (enc) *enc = '\0';
                else {
                    size_t cur_len = strlen(cfg->output_file);
                    if (cur_len + 4 < sizeof(cfg->output_file))
                        strcat(cfg->output_file, ".dec");
                }
            } else {
                int n = snprintf(cfg->output_file, sizeof(cfg->output_file),
                                 "%s.enc", cfg->input_file);
                if (n >= (int)sizeof(cfg->output_file)) {
                    LOG_ERROR("Output file path too long, truncating");
                }
            }
        }
    }
}

void print_config(const config_t *cfg) {
    printf("\n");
    printf("╔══════════════════════════════════════════════════════════╗\n");
    printf("║              CryptoFlow - Configuration                 ║\n");
    printf("╠══════════════════════════════════════════════════════════╣\n");
    printf("║  Input file     : %-38s ║\n", cfg->input_file);
    printf("║  Output file    : %-38s ║\n", cfg->output_file);
    printf("║  Operation      : %-38s ║\n",
           cfg->operation == 0 ? "Encrypt" :
           cfg->operation == 1 ? "Decrypt" : "Benchmark");
    printf("║  Key            : %-38s ║\n", cfg->key);
    printf("║  Processes      : %-38d ║\n", cfg->num_processes);
    printf("║  Threads/worker : %-38d ║\n", cfg->num_threads);
    printf("║  Chunk size     : %-36d KB ║\n", cfg->chunk_size / 1024);
    printf("║  Total workers  : %-38d ║\n", cfg->num_processes * cfg->num_threads);
    printf("╚══════════════════════════════════════════════════════════╝\n");
    printf("\n");
}
