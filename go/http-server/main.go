package main

import (
	"crypto/tls"
	"fmt"
	"log"
	"net/http"
	"os"
	"os/signal"
	"syscall"
	"time"
)

// responseWriter — обёртка над http.ResponseWriter, которая запоминает статус ответа
type responseWriter struct {
	http.ResponseWriter
	statusCode int
}

// WriteHeader перехватывает вызов и сохраняет статус
func (rw *responseWriter) WriteHeader(code int) {
	rw.statusCode = code
	rw.ResponseWriter.WriteHeader(code)
}

// loggingMiddleware — оборачивает обработчик и логирует запросы
func loggingMiddleware(next http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		start := time.Now()

		// Оборачиваем ResponseWriter
		rw := &responseWriter{ResponseWriter: w, statusCode: http.StatusOK}

		// Вызываем следующий обработчик
		next.ServeHTTP(rw, r)

		// Логируем результат
		log.Printf("[%s] %s %s %d %v",
			r.Method,
			r.URL.Path,
			r.RemoteAddr,
			rw.statusCode,
			time.Since(start),
		)
	})
}

func main() {
	// --- Общие обработчики ---

	// Главная страница
	http.HandleFunc("/", func(w http.ResponseWriter, r *http.Request) {
		fmt.Fprintf(w, "Привет, мир! Это общий сервер.\n")
	})

	// Пример API
	http.HandleFunc("/api/hello", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "application/json")
		fmt.Fprintf(w, `{"message": "Hello, world!"}`)
	})

	// Оборачиваем DefaultServeMux в middleware логирования
	handler := loggingMiddleware(http.DefaultServeMux)

	// --- Создаём HTTP-сервер ---
	httpServer := &http.Server{
		Addr:         ":8080",
		Handler:      handler,
		ReadTimeout:  5 * time.Second,
		WriteTimeout: 10 * time.Second,
		IdleTimeout:  120 * time.Second,
	}

	// --- Создаём HTTPS-сервер ---
	// Здесь нужно указать пути к сертификатам (предполагаем, что они лежат рядом)
	certFile := "server.crt"
	keyFile := "server.key"

	// Загружаем сертификат для настройки TLS (опционально, можно просто передать файлы в ListenAndServeTLS)
	cert, err := tls.LoadX509KeyPair(certFile, keyFile)
	if err != nil {
		log.Fatal("Ошибка загрузки сертификатов:", err)
	}

	httpsServer := &http.Server{
		Addr:         ":8443",
		Handler:      handler,
		ReadTimeout:  5 * time.Second,
		WriteTimeout: 10 * time.Second,
		IdleTimeout:  120 * time.Second,
		TLSConfig: &tls.Config{
			Certificates: []tls.Certificate{cert},
			MinVersion:   tls.VersionTLS12,
		},
	}

	// --- Запуск серверов в отдельных горутинах ---
	go func() {
		log.Println("HTTP-сервер запущен на :8080")
		if err := httpServer.ListenAndServe(); err != nil && err != http.ErrServerClosed {
			log.Fatalf("Ошибка HTTP-сервера: %v", err)
		}
	}()

	go func() {
		log.Println("HTTPS-сервер запущен на :8443")
		// Запускаем с уже загруженным TLSConfig (файлы не нужно передавать повторно)
		if err := httpsServer.ListenAndServeTLS("", ""); err != nil && err != http.ErrServerClosed {
			log.Fatalf("Ошибка HTTPS-сервера: %v", err)
		}
	}()

	// --- Ожидание сигнала завершения ---
	quit := make(chan os.Signal, 1)
	signal.Notify(quit, syscall.SIGINT, syscall.SIGTERM)
	<-quit
	log.Println("Завершение работы...")
}