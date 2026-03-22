#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <errno.h>

#include "base_convert_ioctl.h"

#define DEVICE_PATH "/dev/base_convert"
#define BUF_SIZE 128

static void print_usage(const char *prog_name);
static int run_interactive_mode(void);
static int run_file_mode(const char *input_path, const char *output_path);
static int show_stats(void);
static int reset_stats(void);
static int do_convert(int fd, const char *number, int from_base, int to_base, char *result, size_t result_size);

static void print_usage(const char *prog_name)
{
    printf("Usage:\n");
    printf("  %s                      : Interactive mode\n", prog_name);
    printf("  %s <input> <output>     : File mode\n", prog_name);
    printf("  %s --stats              : Show conversion statistics\n", prog_name);
    printf("  %s --reset              : Reset conversion statistics\n", prog_name);
}

static int do_convert(int fd, const char *number, int from_base, int to_base, char *result, size_t result_size)
{
    ssize_t bytes_read;

    if (!number || !result)
        return -1;

    if (ioctl(fd, IOCTL_SET_FROM_BASE, &from_base) < 0)
    {
        perror("ioctl(IOCTL_SET_FROM_BASE)");
        return -1;
    }

    if (ioctl(fd, IOCTL_SET_TO_BASE, &to_base) < 0)
    {
        perror("ioctl(IOCTL_SET_TO_BASE)");
        return -1;
    }

    if (write(fd, number, strlen(number)) < 0)
    {
        perror("write");
        return -1;
    }

    memset(result, 0, result_size);

    close(fd);
    fd = open(DEVICE_PATH, O_RDWR);

    bytes_read = read(fd, result, result_size - 1);
    if (bytes_read < 0)
    {
        perror("read");
        return -1;
    }

    result[bytes_read] = '\0';
    return 0;
}

static int run_interactive_mode(void)
{
    int fd;
    int from_base, to_base;
    char number[BUF_SIZE];
    char result[BUF_SIZE];

    fd = open(DEVICE_PATH, O_RDWR);
    if (fd < 0)
    {
        perror("open");
        return -1;
    }

    printf("=== Base Convert Interactive Mode ===\n");

    printf("Enter number: ");
    if (scanf("%127s", number) != 1)
    {
        printf("Invalid input\n");
        close(fd);
        return -1;
    }

    printf("Enter source base (2, 8, 10, 16): ");
    if (scanf("%d", &from_base) != 1)
    {
        printf("Invalid input\n");
        close(fd);
        return -1;
    }

    printf("Enter target base (2, 8, 10, 16): ");
    if (scanf("%d", &to_base) != 1)
    {
        printf("Invalid input\n");
        close(fd);
        return -1;
    }

    if (do_convert(fd, number, from_base, to_base, result, sizeof(result)) < 0)
    {
        printf("Conversion failed\n");
        close(fd);
        return -1;
    }

    printf("Converted result: %s\n", result);

    close(fd);
    return 0;
}

static int run_file_mode(const char *input_path, const char *output_path)
{
    FILE *fin, *fout;
    int fd;
    char line[256];
    char number[BUF_SIZE];
    char result[BUF_SIZE];
    int from_base, to_base;
    int line_no = 0;

    fin = fopen(input_path, "r");
    if (!fin)
    {
        perror("fopen input");
        return -1;
    }

    fout = fopen(output_path, "w");
    if (!fout)
    {
        perror("fopen output");
        fclose(fin);
        return -1;
    }

    fd = open(DEVICE_PATH, O_RDWR);
    if (fd < 0)
    {
        perror("open");
        fclose(fin);
        fclose(fout);
        return -1;
    }

    fprintf(fout, "=== Base Conversion Results ===\n\n");

    while (fgets(line, sizeof(line), fin))
    {
        line_no++;

        if (line[0] == '\n' || line[0] == '\0')
            continue;

        if (sscanf(line, "%127s %d %d", number, &from_base, &to_base) != 3)
        {
            fprintf(fout, "Line %d: Invalid format\n", line_no);
            continue;
        }

        if (do_convert(fd, number, from_base, to_base, result, sizeof(result)) < 0)
        {
            fprintf(fout, "Line %d: Input: %s %d %d -> ERROR\n",
                    line_no, number, from_base, to_base);
        }
        else
        {
            fprintf(fout, "Line %d: Input: %s %d %d -> Output: %s\n",
                    line_no, number, from_base, to_base, result);
        }
    }

    close(fd);
    fclose(fin);
    fclose(fout);

    printf("Processed file successfully.\n");
    printf("Input : %s\n", input_path);
    printf("Output: %s\n", output_path);

    return 0;
}

static int show_stats(void)
{
    int fd;
    int count = 0;

    fd = open(DEVICE_PATH, O_RDWR);
    if (fd < 0)
    {
        perror("open");
        return -1;
    }

    if (ioctl(fd, IOCTL_GET_CONVERT_CNT, &count) < 0)
    {
        perror("ioctl(IOCTL_GET_CONVERT_CNT)");
        close(fd);
        return -1;
    }

    printf("Successful conversion count: %d\n", count);

    close(fd);
    return 0;
}

static int reset_stats(void)
{
    int fd;

    fd = open(DEVICE_PATH, O_RDWR);
    if (fd < 0)
    {
        perror("open");
        return -1;
    }

    if (ioctl(fd, IOCTL_RESET_STATS) < 0)
    {
        perror("ioctl(IOCTL_RESET_STATS)");
        close(fd);
        return -1;
    }

    printf("Statistics reset successfully.\n");

    close(fd);
    return 0;
}

int main(int argc, char *argv[])
{
    if (argc == 1)
    {
        return run_interactive_mode();
    }

    if (argc == 2)
    {
        if (strcmp(argv[1], "--stats") == 0)
            return show_stats();

        if (strcmp(argv[1], "--reset") == 0)
            return reset_stats();

        print_usage(argv[0]);
        return 1;
    }

    if (argc == 3)
    {
        return run_file_mode(argv[1], argv[2]);
    }

    print_usage(argv[0]);
    return 1;
}