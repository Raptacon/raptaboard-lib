# Third-party notices

raptaboard-lib is under the [MIT license](LICENSE). These parts came from, or follow, other projects:

- **The Gradle build in `wpilib/`** (`build.gradle`, `config.gradle`, `publish.gradle`, `settings.gradle`, `.gitignore`, and the
  tests' `main.cpp`) is based on WPILib's [vendor-template](https://github.com/wpilibsuite/vendor-template), which WPILib provides
  for starting vendor libraries. None of it is in the published library.
- **The Java example robots' `build.gradle` and `settings.gradle`** are based on the templates of WPILib's
  [VS Code extension](https://github.com/wpilibsuite/vscode-wpilib), which it makes new robot projects from, and `CommandsV2.json` is WPILib's.
- **The Gradle wrapper** (`gradlew`, `gradlew.bat` and `gradle/wrapper/`, in `wpilib/` and in each Java example robot) is from
  [Gradle](https://github.com/gradle/gradle), under the Apache License 2.0.
- **ElasticLib**, from the [Elastic dashboard](https://github.com/Gold872/elastic_dashboard) (MIT license, Gold87 and other Elastic
  contributors): `elasticlib.py`, `Elastic.java` and `elasticlib.h` have the same names and behavior, in code of our own.
