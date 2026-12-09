#include "Example.h"

std::unique_ptr<Example> createHelloExample();
std::unique_ptr<Example> createValuesExample();
std::unique_ptr<Example> createEventsExample();
std::unique_ptr<Example> createListsExample();
std::unique_ptr<Example> createNavigationExample();
std::unique_ptr<Example> createWindowsExample();
std::unique_ptr<Example> createGridExample();
std::unique_ptr<Example> createDragDropExample();
std::unique_ptr<Example> createPlaygroundExample();

const std::vector<ExampleInfo> &getExamples()
{
	static const std::vector<ExampleInfo> examples = {
		{"01. Документ", "Загрузить и выгрузить документ без C++-данных.", &createHelloExample},
		{"02. Значения", "RML_VALUE: показать поля C++ в документе и редактировать их контролами.", &createValuesExample},
		{"03. События", "RML_EVENT: кнопки вызывают функции C++, в том числе с аргументами.", &createEventsExample},
		{"04. Списки", "RML_LIST и data-for: добавлять, менять и удалять элементы из C++.", &createListsExample},
		{"05. Навигация", "Клавиатура и геймпад: focus(), tab-index, nav, модальный диалог.", &createNavigationExample},
		{"06. Два окна", "Документы на двух окнах движка с общими данными.", &createWindowsExample},
		{"07. Сетка", "Инвентарь сеткой: flex-wrap и RML_LIST; колонки подстраиваются под окно.", &createGridExample},
		{"08. Перетаскивание", "Инвентарь как в Resident Evil: предметы разного размера, drag and drop.", &createDragDropExample},
		{"09. Песочница", "Всё вместе: HUD, панель, второе окно, горячие клавиши F2-F8.", &createPlaygroundExample},
	};
	return examples;
}
