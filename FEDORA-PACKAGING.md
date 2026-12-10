# Подготовка BND для Fedora

Первый шаг — предложить BND как отдельный RPM с командой `bnd`, которую
можно установить по желанию. Плагины центров приложений стоит предлагать
отдельно после проверки с конкретными версиями GNOME Software и Discover.

1. Выбрать лицензию для проекта, добавить её текст и выпустить тег
   с исходниками. Указать лицензии компонентов в RPM.
2. Собрать чистый RPM и SRPM. Проверить на Fedora сценарий
   `build → verify → install --dry-run → install → run → remove`
   на небольшом примере из репозитория.
3. Опубликовать экспериментальную сборку в Copr и собрать отзывы.
   Приложить к запросу на Fedora Package Review ссылки на код,
   spec, SRPM и результаты проверки.

[Fedora Package Review](https://fedoraproject.org/wiki/SIGs/Package_Review) ·
[Copr](https://docs.copr.fedorainfracloud.org/user_documentation.html)

## Черновик обращения

**Subject — Feedback on packaging BND for Fedora**

Hi Fedora packagers,

I’m working on BND, a small Linux application installer written in C++.
A local BND archive contains an application and a manifest. On Fedora,
BND maps the declared library names to Fedora packages and asks DNF to
install missing dependencies. The application and its launcher are
installed for the current user. The same manifest can be used on other
supported distributions if the application is compatible with their
library versions and ABI.

Before installing, you can run `bnd install --dry-run example.bnd` to see
the package mappings and which dependencies are already present.
`bnd verify` checks SHA-256 against a supplied digest or a companion
file. BND currently handles local files, with no package signing or
update service.

I’d like feedback on packaging the CLI as an optional Fedora RPM. The
repository also contains optional backends for GNOME Software and KDE
Discover. I’d like to discuss those separately once their installation
and removal flows are tested.

Would you be willing to point out any Fedora packaging requirements I
should address before preparing a review request? I’m particularly
interested in feedback on the DNF integration and how best to test it.

[BND source repository](https://github.com/klodpilnevozduh/bnd-pack)
