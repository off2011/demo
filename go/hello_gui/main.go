package main

import (
	"fyne.io/fyne/v2/app"
	"fyne.io/fyne/v2/container"
	"fyne.io/fyne/v2/widget"
)

func main() {
	// Создаём новое приложение
	myApp := app.New()
	// Создаём окно
	myWindow := myApp.NewWindow("Hello World")

	// Создаём виджет с текстом
	label := widget.NewLabel("Hello, World!")

	// Устанавливаем содержимое окна
	myWindow.SetContent(container.NewVBox(
		label,
	))

	// Показываем окно и запускаем приложение
	myWindow.ShowAndRun()
}
