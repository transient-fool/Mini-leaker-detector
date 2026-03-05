// 命令行控制工具
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

void print_usage(const char* prog) {
    printf("Usage: %s <command>\n\n", prog);
    printf("Commands:\n");
    printf("  report  - Generate leak report\n");
    printf("  pause   - Pause tracking\n");
    printf("  resume  - Resume tracking\n");
    printf("  reset   - Reset statistics\n");
    printf("  stats   - Print statistics\n");
    printf("  help    - Show this help\n");
    printf("\nExample:\n");
    printf("  %s report\n", prog);
    printf("  %s stats\n", prog);
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }
    
    const char* command = argv[1];
    
    if (strcmp(command, "help") == 0 || strcmp(command, "--help") == 0 || strcmp(command, "-h") == 0) {
        print_usage(argv[0]);
        return 0;
    }
    
    // 连接到 Unix socket
    const char* socket_path = "/tmp/leak_detector.sock";
    
    int sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        return 1;
    }
    
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, socket_path, sizeof(addr.sun_path) - 1);
    
    if (connect(sock_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        fprintf(stderr, "Error: Cannot connect to leak detector.\n");
        fprintf(stderr, "Make sure the target program is running with leak detector loaded.\n");
        close(sock_fd);
        return 1;
    }
    
    // 发送命令
    write(sock_fd, command, strlen(command));
    write(sock_fd, "\n", 1);
    
    // 接收响应
    char buffer[1024];
    ssize_t n = read(sock_fd, buffer, sizeof(buffer) - 1);
    if (n > 0) {
        buffer[n] = '\0';
        printf("%s", buffer);
    }
    
    close(sock_fd);
    return 0;
}
