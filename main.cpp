#include <iostream>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <csignal>
#include <cstring>

// Структура для обміну даними через mmap
struct SharedData {
    volatile int f_done; 
    volatile int f_res;  
    volatile int g_done; 
    volatile int g_res;  
};


int f(int x) {
    
    sleep(2);
    return 10;
}

int g(int x) {
    sleep(15); 
    return x * 2;
}

int main() {
    int x;
    std::cout << "Введіть ціле число x: ";
    if (!(std::cin >> x)) {
        std::cerr << "Помилка вводу!\n";
        return 1;
    }

    // Створення спільного файлу для mmap
    const char* filename = "shared_calc.bin";
    int fd = open(filename, O_CREAT | O_RDWR | O_TRUNC, 0666);
    if (fd == -1) {
        perror("Помилка open");
        return 1;
    }

    // Задаємо розмір файлу
    if (ftruncate(fd, sizeof(SharedData)) == -1) {
        perror("Помилка ftruncate");
        close(fd);
        return 1;
    }

    // Відображаємо файл у пам'ять
    SharedData* shared = (SharedData*)mmap(NULL, sizeof(SharedData), 
                                           PROT_READ | PROT_WRITE, 
                                           MAP_SHARED, fd, 0);
    if (shared == MAP_FAILED) {
        perror("Помилка mmap");
        close(fd);
        return 1;
    }

    // Ініціалізуємо пам'ять
    shared->f_done = 0;
    shared->g_done = 0;

    pid_t pid_f = fork();
    if (pid_f == 0) {
        int res = f(x);
        shared->f_res = res;
        shared->f_done = 1;
        exit(0);
    }

    pid_t pid_g = fork();
    if (pid_g == 0) {
        int res = g(x);
        shared->g_res = res;
        shared->g_done = 1;
        exit(0);
    }

    // опитування з таймаутами
    bool ask_user = true;
    int time_elapsed_ms = 0;
    const int CHECK_INTERVAL_MS = 100;

    while (true) {
        // Перевірка лінивих обчислень
        if (shared->f_done && shared->f_res == 0) {
            std::cout << "\n[!] f(x) повернула 0. Обчислення g(x) скасовується.\n";
            kill(pid_g, SIGKILL);
            std::cout << "Результат: 0\n";
            break;
        }
        if (shared->g_done && shared->g_res == 0) {
            std::cout << "\n[!] g(x) повернула 0. Обчислення f(x) скасовується.\n";
            kill(pid_f, SIGKILL);
            std::cout << "Результат: 0\n";
            break;
        }

        if (shared->f_done && shared->g_done) {
            std::cout << "\nОбидві функції успішно завершили обчислення.\n";
            std::cout << "Результат: " << (shared->f_res * shared->g_res) << "\n";
            break;
        }

        usleep(CHECK_INTERVAL_MS * 1000);
        time_elapsed_ms += CHECK_INTERVAL_MS;

        if (ask_user && time_elapsed_ms >= 10000) {
            std::cout << "\nМинуло 10 секунд. Оберіть дію:\n"
                      << "1) Продовжити обчислення\n"
                      << "2) Припинити\n"
                      << "3) Продовжити, не перепитуючи більше\n"
                      << "Ваш вибір: ";
            
            int choice;
            std::cin >> choice;

            if (choice == 2) {
                kill(pid_f, SIGKILL);
                kill(pid_g, SIGKILL);
                std::cout << "Обчислення зупинено користувачем. Результат не визначено.\n";
                break;
            } else if (choice == 3) {
                ask_user = false; 
            }
            time_elapsed_ms = 0; 
        }
    }

    // Очищення ресурсів
    waitpid(pid_f, NULL, 0);
    waitpid(pid_g, NULL, 0);

    munmap(shared, sizeof(SharedData));
    close(fd);
    unlink(filename);

    return 0;
}