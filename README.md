# ss-tunnel для Ubuntu 22.04 LTS arm64

В репозитории лежат исходники релиза `v3.3.6` проекта `shadowsocks-c` (ранее `shadowsocks-libev`) и инструкция по сборке `ss-tunnel` для Ubuntu 22.04 LTS (Jammy) из Ubuntu Ports. Каталог [`upstream/`](upstream/) содержит исходники для сборки. Файлы исходного релизного архива сохранены в теге `jammy-arm64-v3.3.6`. [Релиз v3.3.6](https://github.com/shadowsocks/shadowsocks-c/releases/tag/v3.3.6) · [Исходный коммит `c5e8788`](https://github.com/shadowsocks/shadowsocks-c/commit/c5e8788013a37afe54ea1c2b7c03395cccc663cf)

## Версии по расходу CPU на ASUS

Результаты Speedtest на ASUS RT-AX86U отсортированы по расходу CPU на ГБ, от меньшего к большему. Значения приведены в секундах работы CPU процесса `ss-tunnel` на десятичный гигабайт (1000 МБ). Для столбца «Всего» суммарное время CPU делится на суммарный объём трафика в обоих направлениях. Доли скачивания и загрузки в разных прогонах различались. Для `v12` суммированы время и объём двух прогонов с раздельным замером фаз.

В столбце «Коммит исходников» указаны коммиты сборок из этого репозитория. Для Ubuntu Ports приведена версия пакета, для `ax3000t` — MD5 бинарника.

Экономия CPU указана относительно исходной сборки `v3.3.6`. Из её расхода CPU на ГБ вычитается расход сравниваемой сборки, затем разница делится на расход исходной сборки. Для расчёта используются неокруглённые значения столбца «Всего».

| Сборка | Изменения | Коммит исходников | Скачивание | Загрузка | Всего | Экономия CPU к исходной |
|---|---|---|---:|---:|---:|---:|
| [`v15`](versions/ss-tunnel-v15?raw=true) | `v14` с `sendto()` для одиночных UDP-датаграмм | [`5bed071`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/5bed0711e06b241270eb2659b7cecde984fa8200) | 26,98 | 27,41 | 27,11 | 29,6% |
| [`v14`](versions/ss-tunnel-v14?raw=true) | `v13` с точным расчётом индекса Bloom-фильтра умножением | [`7ff82e9`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/7ff82e90accbbe7ddf67224044de4b057d5eb634) | 26,59 | 30,34 | 27,81 | 27,8% |
| [`v13`](versions/ss-tunnel-v13?raw=true) | `v12` с общим пулом случайных IV для одиночных запросов и UDP-пачек | [`aa77baf`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/aa77baf03ce5bb1a7a0dd50a025039ee62407e0b) | 27,93 | 28,11 | 27,99 | 27,3% |
| [`v12`](versions/ss-tunnel-v12?raw=true) | `v11` с OpenSSL 3 для UDP `chacha20-ietf`, переиспользованием хешей IV и пачками до 8 датаграмм | [`ffbf7f8`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/ffbf7f889389fe6af31b2991aeeb6fcf291c6311) | 28,14 | 28,28 | 28,18 | 26,8% |
| [`v10`](versions/ss-tunnel-v10?raw=true) | `v8` с буфером из 21 случайного IV для одиночных UDP-запросов с `chacha20-ietf` | [`57b1581`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/57b15812d4cdb29af406715ed94c36c19ade40d8) | 28,99 | 28,35 | 28,78 | 25,3% |
| [`v8`](versions/ss-tunnel-v8?raw=true) | `v7` с отправкой UDP-ответов напрямую из расшифрованного буфера | [`70c9691`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/70c9691e30f4bc974b8bbab10bebe341bb757cea) | 28,76 | 29,61 | 29,02 | 24,6% |
| [`v9`](versions/ss-tunnel-v9?raw=true) | `v8` с одним поиском клиента и обновлением таймера на группу его UDP-запросов | [`70c9691`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/70c9691e30f4bc974b8bbab10bebe341bb757cea) | 28,82 | 29,76 | 29,04 | 24,6% |
| [`v11`](versions/ss-tunnel-v11?raw=true) | `v10` с переиспользованием дескрипторов `recvmmsg` и готовым адресом сервера при приёме UDP-ответов | [`2c63d35`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/2c63d3535825fa7049c0259b4c53b5a73b3d566a) | 29,05 | 29,02 | 29,05 | 24,6% |
| [`v7`](versions/ss-tunnel-v7?raw=true) | `v6` с пакетной генерацией IV для `chacha20-ietf` | [`70c9691`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/70c9691e30f4bc974b8bbab10bebe341bb757cea) | 29,01 | 32,03 | 29,59 | 23,2% |
| [`v5`](versions/ss-tunnel-v5?raw=true) | `v4` с пакетной обработкой UDP-запросов и генерацией солей AEAD на пачку | [`824b78f`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/824b78f5ad01c8848b8e8a2edee917a455441c00) | 30,10 | 30,80 | 30,36 | 21,2% |
| [`v6`](versions/ss-tunnel-v6?raw=true) | `v5` с подключением исходящих UDP-сокетов к серверу через `connect()` | [`70c9691`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/70c9691e30f4bc974b8bbab10bebe341bb757cea) | 29,56 | 32,15 | 30,44 | 21,0% |
| `ax3000t` | Сборка `ss-tunnel`, MD5 `1aa3b5f30c9676fefb502e99e82e0da7` | — | 29,87 | 31,64 | 30,48 | 20,8% |
| [`v4`](versions/ss-tunnel-v4?raw=true) | `v3` с пакетным приёмом и отправкой UDP-ответов | [`824b78f`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/824b78f5ad01c8848b8e8a2edee917a455441c00) | 30,18 | 37,09 | 32,52 | 15,5% |
| [`v1`](versions/ss-tunnel-v1?raw=true) | Приём и отправка до 32 UDP-ответов за системный вызов | [`94ab598`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/94ab598d7ab5b9df330f267cae960e1bbeca1716) | 32,06 | 38,68 | 34,77 | 9,7% |
| [`v3`](versions/ss-tunnel-v3?raw=true) | Переиспользование UDP-буферов, быстрый доступ к последнему клиенту и готовый заголовок назначения | [`824b78f`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/824b78f5ad01c8848b8e8a2edee917a455441c00) | 34,18 | 37,34 | 35,36 | 8,2% |
| [`v2`](versions/ss-tunnel-v2?raw=true) | `v1` с переиспользованием буферов UDP-запросов и ответов | [`0f3b20d`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/0f3b20d04b19ac76acdcb3ff4eece411640aa64e) | 32,89 | 38,86 | 35,58 | 7,6% |
| [Ubuntu Ports](https://packages.ubuntu.com/jammy/shadowsocks-libev) | Пакет `shadowsocks-libev` из Ubuntu 22.04 LTS (Jammy arm64), [версия `3.3.5+ds-7build1`](https://launchpad.net/ubuntu/+source/shadowsocks-libev/3.3.5+ds-7build1) | — | 37,00 | 41,37 | 38,14 | 1,0% |
| [Исходная `v3.3.6`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/releases/tag/jammy-arm64-v3.3.6) | Исходная сборка `shadowsocks-c` для Jammy arm64 | [`bc3bdc7`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/commit/bc3bdc7a9547444875c08cf79d2a0994c23a75bb) | 37,04 | 40,74 | 38,51 | 0,0% |

## Проверьте систему

```sh
. /etc/os-release
printf '%s\n' "$VERSION_CODENAME"
dpkg --print-architecture
```

Ожидаемый вывод — `jammy` и `arm64`. Команды сборки выполняются на 64-битной Ubuntu Jammy, установленной на ARM64.

Некоторые библиотеки находятся в компоненте `universe`. Если он выключен, включите его перед установкой.

```sh
sudo apt update
sudo apt install --no-install-recommends software-properties-common
sudo add-apt-repository -y universe
```

## Установка готовой сборки

Скачайте архив `ss-tunnel-3.3.6-ubuntu22.04-arm64.tar.gz` и файл `SHA256SUMS` в один каталог. Для скачивания нужен доступ к репозиторию на GitHub. [Готовая сборка](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/releases/tag/jammy-arm64-v3.3.6)

Установите библиотеки для запуска.

```sh
sudo apt update
sudo apt install --no-install-recommends libbloom1 libcork16 libev4 libmbedcrypto7 libsodium23
```

Из каталога со скачанными файлами проверьте контрольную сумму и установите бинарник.

```sh
archive=ss-tunnel-3.3.6-ubuntu22.04-arm64
sha256sum --check SHA256SUMS &&
  tar -xzf "$archive.tar.gz" &&
  sudo install -D -m 0755 "$archive/ss-tunnel" /usr/local/bin/ss-tunnel &&
  /usr/local/bin/ss-tunnel --help
```

## Тестовая сборка v1 для Ubuntu 22.04 LTS arm64

Тестовая сборка `shadowsocks-c` `v3.3.6` для Ubuntu Ports Jammy. `v1` получает до 32 UDP-ответов за вызов `recvmmsg` и отправляет их клиенту через `sendmmsg`. Пакетирование работает в `ss-tunnel` на Linux в направлении от Shadowsocks-сервера к клиенту. При отсутствии соответствующих системных вызовов используется поштучный приём или отправка.

Скачайте [ss-tunnel-v1](versions/ss-tunnel-v1?raw=true) и [файл SHA-256](versions/ss-tunnel-v1.sha256?raw=true) в один каталог. Для скачивания нужен доступ к этому репозиторию.

```sh
sha256sum --check ss-tunnel-v1.sha256
chmod 0755 ss-tunnel-v1
./ss-tunnel-v1 --help
```

Сборка использует системные библиотеки Jammy. Зависимости для запуска перечислены в разделе установки готовой сборки. [Основная инструкция](#установка-готовой-сборки)

Для пересборки возьмите тег `v1` вместо `jammy-arm64-v3.3.6` и выполните те же команды CMake из инструкции. [Сборка из исходников](#сборка-и-установка-из-исходников)

Для сравнения используйте отдельный экземпляр с другим локальным портом. Направьте на него тестовый трафик, сохранив настройки сервера и шифрования. Сравнивайте процессорное время на гигабайт при сопоставимой скорости, отдельно для скачивания и загрузки. Контрольный замер на роутере ASUS составил 37,0 с CPU/ГБ при скачивании и 40,7 с CPU/ГБ при загрузке.

В тесте Jammy arm64 под QEMU 102 ответа двум клиентам пришли в исходном порядке. Оба пакетных вызова обработали группы по 32 датаграммы. В отдельном стендовом замере на 15,84 МБ исходная сборка использовала 25,9 с CPU/ГБ, а `v1` — 20,8–22,1 с CPU/ГБ. Эти числа относятся к стенду QEMU.

Исходные файлы и условия распространения доступны в [`upstream/`](upstream/). [COPYING](upstream/COPYING) · [LICENSE](upstream/LICENSE)

На роутере ASUS в прогоне `v1` скачано 131 МБ и загружено 91 МБ. Процессорное время измерялось через `/proc` с шагом 2 секунды.

| Направление | Исходная сборка, с CPU/ГБ | `v1`, с CPU/ГБ |
|---|---:|---:|
| Скачивание | 37,0 | 32,1 |
| Загрузка | 40,7 | 38,7 |
| Весь прогон | 38,5 | 34,8 |

## Тестовая сборка v2 для Ubuntu 22.04 LTS arm64

`v2` сохраняет пакетный приём и отправку до 32 UDP-ответов из `v1` и переиспользует буферы UDP-запросов и ответов между вызовами обработчиков `ss-tunnel`.

Скачайте [ss-tunnel-v2](versions/ss-tunnel-v2?raw=true) и [файл SHA-256](versions/ss-tunnel-v2.sha256?raw=true) в один каталог.

```sh
sha256sum --check ss-tunnel-v2.sha256
chmod 0755 ss-tunnel-v2
./ss-tunnel-v2 --help
```

В трёх стендовых прогонах под QEMU `v1` использовала 17,8–21,1 с CPU/ГБ, а `v2` — 18,7–21,8 с CPU/ГБ. В этом тесте стабильного выигрыша от `v2` не наблюдалось.

Для пересборки возьмите тег `v2` и выполните команды CMake из раздела ниже. Для проверки на ASUS сравнивайте с `v1` при одинаковых настройках и сопоставимой скорости.

## Сборки v3, v4 и v5 для Ubuntu 22.04 LTS arm64

| Сборка | Изменения | Файлы |
|---|---|---|
| `v3` | Переиспользуемые UDP-буферы, быстрый доступ к последнему клиенту и заранее записанный заголовок назначения | [Бинарник](versions/ss-tunnel-v3?raw=true) · [SHA-256](versions/ss-tunnel-v3.sha256?raw=true) |
| `v4` | Функции `v3` плюс приём и отправка до 32 UDP-ответов за вызов | [Бинарник](versions/ss-tunnel-v4?raw=true) · [SHA-256](versions/ss-tunnel-v4.sha256?raw=true) |
| `v5` | Функции `v4` плюс пакетный приём запросов, пакетная отправка через сокет одного клиента и генерация солей AEAD на входную пачку | [Бинарник](versions/ss-tunnel-v5?raw=true) · [SHA-256](versions/ss-tunnel-v5.sha256?raw=true) |

Скачайте бинарник и его контрольную сумму в один каталог. Например, для `v5` выполните следующие команды.

```sh
sha256sum --check ss-tunnel-v5.sha256
chmod 0755 ss-tunnel-v5
./ss-tunnel-v5 --help
```

Чтобы пересобрать одну из этих версий, возьмите тег `v5`, выполните команды CMake ниже и добавьте к конфигурации `-DSS_TUNNEL_UDP_STAGE=3`, `=4` или `=5`. По умолчанию собирается `v5`. `chacha20-ietf` использует потоковое шифрование. Генерацию солей пачками можно измерить на AEAD-методе, например `chacha20-ietf-poly1305`, с одинаковым шифром на обоих концах туннеля.

На стенде Jammy arm64 под QEMU проверены порядок датаграмм для двух клиентов, IPv4, IPv6 и доменное имя назначения. В `v5` пачки по 32 подтверждены в обоих направлениях. В тесте с `chacha20-ietf-poly1305` libsodium Jammy получила 32 соли из четырёх вызовов `getrandom`.

Два стендовых прогона каждой сборки передавали по 26,75 МБ полезных данных в обе стороны. Результаты относятся к QEMU.

| Сборка | `chacha20-ietf`, с CPU/ГБ | `chacha20-ietf-poly1305`, с CPU/ГБ |
|---|---:|---:|
| `v3` | 13,1 | 29,2–29,9 |
| `v4` | 17,2 | 29,9–31,4 |
| `v5` | 16,8 | 32,9–36,6 |

## Сборки v6–v9 для Ubuntu 22.04 LTS arm64

Каждая сборка включает изменения предыдущей. Сравнивайте соседние версии, чтобы измерить вклад очередной оптимизации.

| Сборка | Изменение | Файлы |
|---|---|---|
| `v6` | `connect()` UDP-сокета к фиксированному Shadowsocks-серверу на Linux. Если `connect()` завершается ошибкой, сокет продолжает отправлять датаграммы с явным адресом. | [Бинарник](versions/ss-tunnel-v6?raw=true) · [SHA-256](versions/ss-tunnel-v6.sha256?raw=true) |
| `v7` | Пакетная генерация 12-байтовых IV для UDP с `chacha20-ietf`. Каждая датаграмма получает свою порцию случайных байтов. | [Бинарник](versions/ss-tunnel-v7?raw=true) · [SHA-256](versions/ss-tunnel-v7.sha256?raw=true) |
| `v8` | Отправка UDP-ответов напрямую из расшифрованного буфера с указателем на начало полезной нагрузки. | [Бинарник](versions/ss-tunnel-v8?raw=true) · [SHA-256](versions/ss-tunnel-v8.sha256?raw=true) |
| `v9` | Один поиск контекста клиента и одно обновление таймера на группу последовательных UDP-запросов одного клиента в пачке. | [Бинарник](versions/ss-tunnel-v9?raw=true) · [SHA-256](versions/ss-tunnel-v9.sha256?raw=true) |

Скачайте выбранную пару файлов в один каталог. Например, для первого сравнения выполните следующие команды.

```sh
sha256sum --check ss-tunnel-v6.sha256
chmod 0755 ss-tunnel-v6
./ss-tunnel-v6 --help
```

Для пересборки возьмите тег `v9` и выполните инструкцию ниже, добавив к команде `cmake -S upstream` параметр `-DSS_TUNNEL_UDP_STAGE=6`, `=7`, `=8` или `=9`. Для Speedtest используйте один сервер и одинаковые настройки туннеля. Сравнивайте CPU-секунды на ГБ, скорость и потери UDP отдельно в каждом направлении. [Сборка из исходников](#сборка-и-установка-из-исходников)

На стенде Jammy arm64 под QEMU все четыре сборки сохранили порядок 102 ответов для двух клиентов, включая пустые датаграммы. Для пачки из 32 пакетов с `chacha20-ietf` число вызовов `getrandom` сократилось с 32 в `v6` до двух в `v7`. В `v9` после запуска таймера нового клиента оставшиеся 31 пакет той же пачки прошли без повторных вызовов `ev_timer_again`.

## Сборка v10 для Ubuntu 22.04 LTS arm64

`v10` добавляет к `v8` буфер случайных IV для одиночных UDP-запросов с `chacha20-ietf`. Один вызов генератора libsodium выдаёт 252 байта, из которых обработчик последовательно берёт 21 IV по 12 байт. Для пачек из нескольких датаграмм сохраняется генерация на всю пачку. AEAD продолжает использовать отдельные соли.

Скачайте [ss-tunnel-v10](versions/ss-tunnel-v10?raw=true) и [файл SHA-256](versions/ss-tunnel-v10.sha256?raw=true) в один каталог.

```sh
sha256sum --check ss-tunnel-v10.sha256
chmod 0755 ss-tunnel-v10
./ss-tunnel-v10 --help
```

Для пересборки возьмите тег `v10` и добавьте `-DSS_TUNNEL_UDP_STAGE=10` к команде CMake ниже. В Speedtest сравнивайте `v10` с `v8` при одинаковом шифре и на одном сервере.

На стенде Jammy arm64 под QEMU 63 одиночных UDP-запроса получили IV за три вызова `getrandom`. Проверены также смешанная нагрузка с пачкой из 32 запросов, режим приёма через `recvfrom` и обмен данными с AEAD.

## Сборка v11 для Ubuntu 22.04 LTS arm64

`v11` добавляет к `v10` переиспользование дескрипторов `recvmmsg` для приёма ответов на подключённых UDP-сокетах Linux. Адрес Shadowsocks-сервера известен после `connect()`, поэтому ядру не нужно возвращать его с каждой датаграммой. Для сокетов без `connect()` сохраняется получение адреса отправителя. Если `recvmmsg` недоступен, приём работает через `recvfrom`.

Скачайте [ss-tunnel-v11](versions/ss-tunnel-v11?raw=true) и [файл SHA-256](versions/ss-tunnel-v11.sha256?raw=true) в один каталог.

```sh
sha256sum --check ss-tunnel-v11.sha256
chmod 0755 ss-tunnel-v11
./ss-tunnel-v11 --help
```

Для пересборки возьмите тег `v11` и добавьте `-DSS_TUNNEL_UDP_STAGE=11` к команде CMake ниже. В Speedtest сравнивайте `v11` с `v10` при одинаковых настройках и на одном сервере.

## Сборка v12 для Ubuntu 22.04 LTS arm64

`v12` переиспользует дескрипторы приёма из `v11`, применяет OpenSSL 3 для UDP с `chacha20-ietf` и использует одну пару хешей IV для проверки и записи в Bloom-фильтры. Максимальный размер UDP-пачки — 8 датаграмм. Сборке нужна библиотека `libssl3`.

Скачайте [ss-tunnel-v12](versions/ss-tunnel-v12?raw=true) и [файл SHA-256](versions/ss-tunnel-v12.sha256?raw=true) в один каталог.

```sh
sudo apt install --no-install-recommends libssl3
sha256sum --check ss-tunnel-v12.sha256
chmod 0755 ss-tunnel-v12
./ss-tunnel-v12 --help
```

Для пересборки возьмите тег `v12`, установите `libssl-dev` вместе с зависимостями из раздела ниже и настройте CMake с теми же параметрами, что у готовой сборки.

```sh
cmake -S upstream -B build-jammy-arm64 -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DWITH_EMBEDDED_SRC=OFF -DWITH_STATIC=OFF -DBUILD_TESTING=OFF \
  -DSS_TUNNEL_UDP_STAGE=11 -DSS_TUNNEL_UDP_BATCH_SIZE=8 \
  -DSS_TUNNEL_OPENSSL_CHACHA20=ON -DSS_TUNNEL_BLOOM_HASH_REUSE=ON
cmake --build build-jammy-arm64 --target ss-tunnel-shared --parallel 2
strip build-jammy-arm64/shared/bin/ss-tunnel
```

Локальный тест UDP на ASUS RT-AX86U с `chacha20-ietf` использовал датаграммы по 1200 байт и пакетную подачу. Медиана трёх прогонов показала на 4,3% меньше времени CPU при скачивании и на 2,5% при загрузке по сравнению с `v10`.

В двух прогонах Speedtest с раздельным замером фаз `v12` израсходовал 11,64 с CPU на 413 МБ, в среднем 28,18 с/ГБ. На скачивание ушло 8,02 с CPU на 285 МБ, на загрузку — 3,62 с на 128 МБ. Фазы выделены по сетевым счётчикам с интервалом 250 мс.

### Проверка правил OUTPUT_IP на ASUS

[prepare-asus-output-ip.sh](tools/prepare-asus-output-ip.sh) запускается в системе роутера с доступом к `iptables` и `ipset`. Скрипт проверяет, что все правила `OUTPUT_IP` сопоставляют только IPv4-адрес назначения и переходят в `logdrop_ip`. Он сохраняет текущие правила, готовит один поиск по набору `hash:net` с тем же переходом и проверяет команды в режиме `iptables-restore --test`. Действующая цепочка остаётся активной на время проверки.

```sh
sh tools/prepare-asus-output-ip.sh
```

Выведенный каталог содержит `original.rules`, `ipset.restore`, `apply.rules` и `rollback.rules` для отдельного замера. Перед таким замером сверяют `original.rules` с текущей цепочкой, создают набор через `ipset restore` и загружают `apply.rules` через `iptables-restore --noflush`. Для возврата исходных правил загружают `rollback.rules` тем же способом, затем удаляют набор. Выигрыш на реальном трафике пока не измерен.

## Сборки v13–v15 для Ubuntu 22.04 LTS arm64

Эта серия собирается на базе `v12` для сравнения правок по одной. Установите `libssl3` для запуска готовых бинарников.

| Сборка | Что добавлено | Дополнительный параметр CMake |
|---|---|---|
| [`v13`](versions/ss-tunnel-v13?raw=true) · [SHA-256](versions/ss-tunnel-v13.sha256?raw=true) | Один буфер из 21 случайного IV для одиночных запросов и пачек UDP с `chacha20-ietf` | `-DSS_TUNNEL_UDP_SHARED_IV_POOL=ON` |
| [`v14`](versions/ss-tunnel-v14?raw=true) · [SHA-256](versions/ss-tunnel-v14.sha256?raw=true) | Точный расчёт битовых индексов Bloom-фильтров умножением с предвычисленным коэффициентом | `-DSS_TUNNEL_BLOOM_FAST_INDEX=ON` |
| [`v15`](versions/ss-tunnel-v15?raw=true) · [SHA-256](versions/ss-tunnel-v15.sha256?raw=true) | Вызов `sendto()` для одной датаграммы, `sendmmsg()` для пачки | `-DSS_TUNNEL_UDP_SINGLE_SENDTO=ON` |

Сохраните бинарник и его файл SHA-256 в одном каталоге.

```sh
version=v13
sha256sum --check "ss-tunnel-$version.sha256"
chmod 0755 "ss-tunnel-$version"
./ss-tunnel-"$version" --help
```

Для пересборки выберите тег нужной версии. К параметрам CMake для `v12` добавьте параметры из таблицы до выбранной версии включительно.

В первом Speedtest `v13` израсходовал 5,25 с CPU на скачивание 188 МБ и 2,53 с CPU на загрузку 90 МБ. Результат этого прогона внесён в таблицу расхода CPU.

В первом Speedtest `v14` израсходовал 4,84 с CPU на скачивание 182 МБ и 2,64 с CPU на загрузку 87 МБ.

В первом Speedtest `v15` израсходовал 6,80 с CPU на скачивание 252 МБ и 2,96 с CPU на загрузку 108 МБ.

## Сборка и установка из исходников

Установите инструменты сборки и заголовочные файлы библиотек из Ubuntu Ports.

```sh
sudo apt update
sudo apt install --no-install-recommends \
  git build-essential cmake ninja-build file \
  libbloom-dev libc-ares-dev libcork-dev libcorkipset-dev \
  libev-dev libmbedtls-dev libpcre2-dev libsodium-dev
```

Клонируйте репозиторий тем способом, который настроен у вас для приватных репозиториев GitHub. Для HTTPS используйте следующий адрес.

```sh
git clone https://github.com/terentev/shadowsocks-libev-ubuntu-jammy.git
cd shadowsocks-libev-ubuntu-jammy
git checkout jammy-arm64-v3.3.6
```

Настройте CMake на системные библиотеки Jammy и соберите цель `ss-tunnel-shared`. На устройствах с небольшим объёмом памяти можно уменьшить `--parallel` до `1`.

```sh
cmake -S upstream -B build-jammy-arm64 -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DWITH_EMBEDDED_SRC=OFF \
  -DWITH_STATIC=OFF \
  -DBUILD_TESTING=OFF
cmake --build build-jammy-arm64 --target ss-tunnel-shared --parallel 2
```

Проверьте архитектуру, динамические зависимости и версию. `file` должен показать `ARM aarch64`, а `ldd` — разрешить все системные библиотеки. В начале справки должна быть строка `shadowsocks-libev 3.3.6`.

```sh
file build-jammy-arm64/shared/bin/ss-tunnel
ldd build-jammy-arm64/shared/bin/ss-tunnel
./build-jammy-arm64/shared/bin/ss-tunnel --help
```

```sh
sudo install -D -m 0755 build-jammy-arm64/shared/bin/ss-tunnel /usr/local/bin/ss-tunnel
/usr/local/bin/ss-tunnel --help
```

## Настройка и запуск

Для работы нужен доступный сервер Shadowsocks. `ss-tunnel` принимает соединения на локальном порту и пересылает их через этот сервер на указанный адрес. В примере DNS-запросы к `127.0.0.1:5353` идут через Shadowsocks на DNS-сервер `1.1.1.1:53`.

Создайте каталог для конфигурации.

```sh
install -d -m 0700 "$HOME/.config/ss-tunnel"
```

Создайте в нём `config.json`. Укажите адрес, порт, пароль и метод шифрования вашего сервера. Для проверки UDP сервер Shadowsocks должен поддерживать UDP-ретрансляцию.

```json
{
  "server": "ss.example.com",
  "server_port": 8388,
  "local_address": "127.0.0.1",
  "local_port": 5353,
  "password": "ЗАМЕНИТЕ_НА_ПАРОЛЬ_СЕРВЕРА",
  "method": "chacha20-ietf-poly1305",
  "tunnel_address": "1.1.1.1:53",
  "mode": "tcp_and_udp"
}
```

Ограничьте доступ к файлу с паролем и запустите `ss-tunnel` от своего пользователя.

```sh
chmod 0600 "$HOME/.config/ss-tunnel/config.json"
/usr/local/bin/ss-tunnel -c "$HOME/.config/ss-tunnel/config.json" -v
```

Пока туннель работает, выполните в другом терминале по одному DNS-запросу через UDP и TCP. Успешный запрос возвращает IP-адрес в секции `ANSWER SECTION`.

```sh
sudo apt install dnsutils
dig @127.0.0.1 -p 5353 example.com A +time=3 +tries=1
dig @127.0.0.1 -p 5353 example.com A +tcp +time=3 +tries=1
```

Если порт занят, укажите свободный `local_port` и подставьте его в команды `dig`. При тайм-ауте проверьте журнал `ss-tunnel`, совпадение параметров сервера и доступность `tunnel_address` с сервера Shadowsocks. Полный список параметров выводит `/usr/local/bin/ss-tunnel --help`.

Для остановки нажмите `Ctrl+C` в терминале с туннелем. Для удаления программы выполните `sudo rm /usr/local/bin/ss-tunnel`. Конфигурация хранится в `~/.config/ss-tunnel/`.

## Лицензия

Условия распространения приведены в [`upstream/COPYING`](upstream/COPYING) и [`upstream/LICENSE`](upstream/LICENSE). Исходники, соответствующие бинарнику, доступны по тегу [`jammy-arm64-v3.3.6`](https://github.com/terentev/shadowsocks-libev-ubuntu-jammy/tree/jammy-arm64-v3.3.6).
