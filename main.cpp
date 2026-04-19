#include <iostream>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <csignal>
#include <cstring>

// Структура для обміну даними через mmap
struct SharedData {
    volatile int f_done; // Прапорець завершення f(x) (0 - працює, 1 - завершено)
    volatile int f_res;  // Результат f(x)
    volatile int g_done; // Прапорець завершення g(x)
    volatile int g_res;  // Результат g(x)
};

// ==========================================================
// Ваші "чисті" функції. Викладач може змінювати їхній вміст.
// ==========================================================
int f(int x) {
    // Приклад 1: зациклення
    // while(true) {} 
    
    // Приклад 2: довге обчислення, що повертає 0 (спровокує швидке завершення)
    // sleep(5); return 0;
    
    sleep(2);
    return 10;
}

int g(int x) {
    // Приклад: зависання
    sleep(15); 
    return x * 2;
}
// ==========================================================

int main() {
    int x;
    std::cout << "Введіть ціле число x: ";
    if (!(std::cin >> x)) {
        std::cerr << "Помилка вводу!\n";
        return 1;
    }

    // 1. Створення спільного файлу для mmap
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

    // 2. Запуск процесу для f(x)
    pid_t pid_f = fork();
    if (pid_f == 0) {
        int res = f(x);
        shared->f_res = res;
        shared->f_done = 1;
        exit(0);
    }

    // 3. Запуск процесу для g(x)
    pid_t pid_g = fork();
    if (pid_g == 0) {
        int res = g(x);
        shared->g_res = res;
        shared->g_done = 1;
        exit(0);
    }

    // 4. Головний цикл (опитування з таймаутами)
    bool ask_user = true;
    int time_elapsed_ms = 0;
    const int CHECK_INTERVAL_MS = 100; // Інтервал перевірки (100 мс)

    while (true) {
        // Перевірка лінивих обчислень (Кліні: 0 * x = 0)
        if (shared->f_done && shared->f_res == 0) {
            std::cout << "\n[!] f(x) повернула 0. Обчислення g(x) скасовується.\n";
            kill(pid_g, SIGKILL); // Примусово зупиняємо g(x), бо вона "чиста" і не знає про зупинку
            std::cout << "Результат: 0\n";
            break;
        }
        if (shared->g_done && shared->g_res == 0) {
            std::cout << "\n[!] g(x) повернула 0. Обчислення f(x) скасовується.\n";
            kill(pid_f, SIGKILL);
            std::cout << "Результат: 0\n";
            break;
        }

        // Перевірка, чи обидві функції успішно завершились з ненульовим результатом
        if (shared->f_done && shared->g_done) {
            std::cout << "\nОбидві функції успішно завершили обчислення.\n";
            std::cout << "Результат: " << (shared->f_res * shared->g_res) << "\n";
            break;
        }

        // Чекаємо 100 мілісекунд
        usleep(CHECK_INTERVAL_MS * 1000);
        time_elapsed_ms += CHECK_INTERVAL_MS;

        // Кожні 10 секунд (10 000 мс) запитуємо користувача
        if (ask_user && time_elapsed_ms >= 10000) {
            std::cout << "\nМинуло 10 секунд. Оберіть дію:\n"
                      << "1) Продовжити обчислення\n"
                      << "2) Припинити\n"
                      << "3) Продовжити, не перепитуючи більше\n"
                      << "Ваш вибір: ";
            
            int choice;
            std::cin >> choice;

            if (choice == 2) {
                // Вбиваємо обидва процеси, якщо користувач обрав зупинку
                kill(pid_f, SIGKILL);
                kill(pid_g, SIGKILL);
                std::cout << "Обчислення зупинено користувачем. Результат не визначено.\n";
                break;
            } else if (choice == 3) {
                ask_user = false; // Вимикаємо подальші запити
            }
            
            // Скидаємо таймер незалежно від того, вибрали 1 чи 3
            time_elapsed_ms = 0; 
        }
    }

    // 5. Очищення ресурсів
    // Дочекаємось завершення зомбі-процесів
    waitpid(pid_f, NULL, 0);
    waitpid(pid_g, NULL, 0);

    // Звільняємо пам'ять і видаляємо файл
    munmap(shared, sizeof(SharedData));
    close(fd);
    unlink(filename);

    return 0;
}