# Визуализация Snap

Поиск привязок временно отключён при переходе редактора на `SketchProjection`.
Пока `SketchEditor` создаёт `SnapTool` без функции `Query`, инструменты используют координаты курсора на XY.
Ниже описан путь подсказки после подключения поиска.

[SnapTool](../../src/app/editor/tool/SnapTool.cc) публикует [SnapFeedback](../../src/app/editor/render/snap/SnapFeedback.h) в [OverlayModel](../../src/app/editor/OverlayModel.h).
[RenderSceneBuilder](../../src/app/editor/render/RenderSceneBuilder.cc) подсвечивает исходные точки и кривые эскиза из `SketchPrimitives`.
[SnapFeedbackBuilder](../../src/app/editor/render/snap/SnapFeedbackBuilder.cc) добавляет направляющие и символ привязки поверх предпросмотра.
Подсказки не участвуют в выборе геометрии.

## Контракт данных

```cpp
namespace app {

enum class SnapGlyph { None, Point, Endpoint, Midpoint, Center, Intersection, Direction };
enum class SnapGuideExtent { Segment, InfiniteLine };

struct SnapGuide {
    core::sketch::Line2 line;
    SnapGuideExtent extent = SnapGuideExtent::Segment;
};

struct SnapFeedback {
    core::sketch::Vec2 position;
    SnapGlyph glyph = SnapGlyph::None;
    std::vector<core::sketch::GeometryRef> sources;
    std::vector<SnapGuide> guides;
};

}  // namespace app
```

`position` и концы `line` заданы в координатах эскиза, в тех же единицах, что геометрия текущего `Sketch`. Для `InfiniteLine` две различные точки определяют опорную прямую; builder обрезает её границами viewport. Для `Segment` рисуется конечный отрезок. Producer передаёт конечные числовые координаты и ненулевое направление.

`sources` содержит публичные ссылки на сущности текущего эскиза: `Whole` подсвечивает исходную геометрию, `Start`/`End`/`Center` — соответствующий точечный элемент. Для середины отрезка источником служит `Whole` линии, а вычисленная середина хранится в `position`. Создавать фиктивный `EntityId` или точечную сущность для такого site не требуется.

`SnapFeedback` владеет значениями: контейнеры запроса или временные результаты геометрического поиска могут быть уничтожены после публикации. `GeometryRef` не владеет сущностью и не делает её координаты неизменяемыми. Подсветка источника читается из текущего `Sketch`, поэтому producer отвечает за согласованность позиции и ссылок.

Символы различаются формой, поэтому смысл подсказки виден и без различения цветов:

| `SnapGlyph` | Форма |
| --- | --- |
| `None` | Только источники и направляющие, без символа |
| `Point` | Плюс |
| `Endpoint` | Квадрат |
| `Midpoint` | Треугольник |
| `Center` | Кольцо |
| `Intersection` | Диагональный крест |
| `Direction` | Ромб; направление показывает guide |

## Публикация

Producer создаёт полное новое значение и передаёт его через `setSnapFeedback`. Повторный вызов заменяет предыдущую подсказку целиком, включая `sources` и `guides`.

```cpp
#include <numeric>
#include <utility>

#include "OverlayModel.h"

namespace sketch = core::sketch;

void showMidpoint(OverlayModel& overlay, sketch::EntityId lineId, const sketch::Line2& line) {
    app::SnapFeedback feedback;
    feedback.position = {std::midpoint(line.start.x, line.end.x), std::midpoint(line.start.y, line.end.y)};
    feedback.glyph = app::SnapGlyph::Midpoint;
    feedback.sources = {{lineId, sketch::SubElement::Whole}};
    overlay.setSnapFeedback(std::move(feedback));
}
```

Здесь `lineId` и `line` должны относиться к одной актуальной сущности текущего эскиза. Публикация показывает середину без `Sketch::addPoint`, изменения selection или записи в массивы preview. Выбор этой середины и передача её инструменту выполняются отдельно.

Для уже найденного пересечения передаются обе исходные кривые:

```cpp
void showIntersection(OverlayModel& overlay, sketch::Vec2 intersection,
                      sketch::EntityId firstCurve, sketch::EntityId secondCurve) {
    app::SnapFeedback feedback;
    feedback.position = intersection;
    feedback.glyph = app::SnapGlyph::Intersection;
    feedback.sources = {{firstCurve, sketch::SubElement::Whole},
                        {secondCurve, sketch::SubElement::Whole}};
    overlay.setSnapFeedback(std::move(feedback));
}
```

Направляющая через опорную точку может быть бесконечной. В примере producer уже вычислил допустимую горизонтальную позицию `resolved` с той же координатой Y, что у `anchor`:

```cpp
void showHorizontalGuide(OverlayModel& overlay, sketch::Vec2 anchor, sketch::Vec2 resolved) {
    app::SnapFeedback feedback;
    feedback.position = resolved;
    feedback.glyph = app::SnapGlyph::Direction;
    feedback.guides.push_back({sketch::Line2{anchor, {anchor.x + 1.0, anchor.y}},
                              app::SnapGuideExtent::InfiniteLine});
    overlay.setSnapFeedback(std::move(feedback));
}
```

Вместо очень длинного отрезка передаются две точки опорной прямой. Для подсказки продления от конца исходного отрезка до пересечения используется `SnapGuideExtent::Segment`.

Текущая подсказка доступна через `OverlayModel::snapFeedback()`. Вызов `clearSnap()` удаляет её целиком.
Если активные объекты есть, а подходящего кандидата нет, `SnapTool` может передать только `sources` с `SnapGlyph::None`.

## Жизненный цикл и перерисовка

После `setSnapFeedback` или `clearSnap` владелец инструмента запрашивает перерисовку. При следующем вызове `RenderSceneBuilder::rebuild()`
построитель обновляет подсветку и экранные слои. За актуальность привязки отвечает инструмент.

1. Публиковать результат свежего запроса для текущего инструмента и текущего эскиза. Принадлежность `EntityId` конкретному эскизу не проверяется каналом визуализации: в разных эскизах одинаковые ID могут обозначать разные сущности.
2. Пересчитывать или очищать подсказку при изменении модели, допустимых источников, шага инструмента, модификаторов и камеры. В частности, redraw после zoom обновляет экранную геометрию, но не проверяет допустимость старого snap.
3. Очищать подсказку при отсутствии кандидата, отмене/завершении ввода, смене инструмента или документа, подавлении snap и уходе указателя, если interaction явно не удерживает подсказку.
4. Не использовать показанную подсказку как доказательство постоянного ограничения. Совпадение координат и символ направления не создают `Coincident`, `Horizontal`, `Parallel` или другие constraints.

Builder пропускает недоступные ссылки и некорректные примитивы при формировании изображения. Это защитная обработка presentation; она не заменяет проверку свежести запроса producer и не связывает сохранённую позицию с обновлённой геометрией.

| Вызов | Preview | Пользовательская selection | Snap feedback |
| --- | --- | --- | --- |
| `clearPreview()` | Очищает | Сохраняет | Сохраняет |
| `clearSelection()` | Сохраняет | Очищает | Сохраняет |
| `clearSnap()` | Сохраняет | Сохраняет | Очищает |
| `clear()` | Очищает | Очищает | Очищает |

## Стили и единицы экрана

В [SnapFeedbackStyle](../../src/app/editor/render/snap/SnapFeedbackStyle.h) поля `marker`, `referenceCurve` и `guide` имеют тип `StrokeStyle`.
Поле `referencePoint` имеет тип `PointStyle`, а `sizePx` задаёт диаметр точки. Размер символа `glyphSizePx` по умолчанию равен 10.
Размеры и толщины заданы в логических пикселях и сохраняются при изменении масштаба.

`appendSnapFeedback` проецирует позицию и концы направляющих через `Camera3D::worldToScreen`, обрезает направляющие по границам
области просмотра и добавляет `Edge` в слой `CoordinateSpace::Screen`. Пересчёт в физические пиксели с учётом DPR выполняет рендер.

## Преобразование результата SnapSystem

`SnapTool::snapVisual` сначала выбирает символ точечной привязки. Если символ ещё не задан, учитывается привязка направления.

| Результат | `app::SnapGlyph` |
| --- | --- |
| `Coincident` для `Whole` | `Point` |
| `Coincident` для подэлемента | `Endpoint` |
| `Midpoint` | `Midpoint` |
| `Intersection` | `Intersection` |
| `Tangent` | `Point` |
| `Horizontal`, `Vertical`, `Parallel`, `Perpendicular` | `Direction` |

Инструмент добавляет активные объекты и источники привязки в `sources`. Направляющие из `raysSnap` передаются как `Segment`.
Если результат непустой, а символ ещё не выбран, используется `Direction`.
