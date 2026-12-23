#include <QAbstractItemView>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWidget>

class Launcher final : public QWidget {
public:
    Launcher() {
        setWindowTitle("NativeD3D12 — programy Windows");
        resize(680, 420);

        auto *layout = new QVBoxLayout(this);
        auto *intro = new QLabel(
            "Dodaj instalator lub program .exe i uruchom go w wybranym prefiksie Wine.", this);
        intro->setWordWrap(true);
        layout->addWidget(intro);

        entries_ = new QListWidget(this);
        entries_->setSelectionMode(QAbstractItemView::SingleSelection);
        layout->addWidget(entries_, 1);

        auto *buttons = new QHBoxLayout();
        auto *add = new QPushButton("Dodaj .exe…", this);
        auto *run = new QPushButton("Uruchom", this);
        auto *remove = new QPushButton("Usuń z listy", this);
        auto *prefix = new QPushButton("Wybierz prefiks Wine…", this);
        buttons->addWidget(add);
        buttons->addWidget(run);
        buttons->addWidget(remove);
        buttons->addStretch(1);
        buttons->addWidget(prefix);
        layout->addLayout(buttons);

        status_ = new QLabel(this);
        status_->setWordWrap(true);
        layout->addWidget(status_);

        connect(add, &QPushButton::clicked, this, [this] { addExe(); });
        connect(run, &QPushButton::clicked, this, [this] { runExe(); });
        connect(remove, &QPushButton::clicked, this, [this] { removeExe(); });
        connect(prefix, &QPushButton::clicked, this, [this] { choosePrefix(); });
        connect(entries_, &QListWidget::itemDoubleClicked, this,
                [this](QListWidgetItem *) { runExe(); });
        loadEntries();
        status_->setText(
            "Wine ładuje programy PE/Win32. Renderowanie D3D12 jest w budowie; "
            "NativeD3D12 nie używa VKD3D, DXVK, Vulkan ani OpenGL.");
        status_->setToolTip("Prefiks Wine: " + prefixPath());
    }

private:
    QSettings settings_{"NativeD3D12", "Launcher"};
    QListWidget *entries_ = nullptr;
    QLabel *status_ = nullptr;

    QString prefixPath() const {
        const QString configured = settings_.value("winePrefix").toString();
        if (!configured.isEmpty()) return configured;
        return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
               "/prefixes/default";
    }

    void loadEntries() {
        const QStringList programs = settings_.value("programs").toStringList();
        for (const QString &program : programs)
            if (QFileInfo::exists(program)) entries_->addItem(program);
    }

    void saveEntries() {
        QStringList programs;
        for (int i = 0; i < entries_->count(); ++i)
            programs.push_back(entries_->item(i)->text());
        settings_.setValue("programs", programs);
    }

    void addExe() {
        const QString path = QFileDialog::getOpenFileName(
            this, "Wybierz program lub instalator Windows", QString(),
            "Pliki Windows (*.exe);;Wszystkie pliki (*)");
        if (path.isEmpty()) return;
        for (int i = 0; i < entries_->count(); ++i)
            if (entries_->item(i)->text() == path) return;
        entries_->addItem(path);
        entries_->setCurrentRow(entries_->count() - 1);
        saveEntries();
    }

    void removeExe() {
        const int row = entries_->currentRow();
        if (row >= 0) delete entries_->takeItem(row);
        saveEntries();
    }

    void choosePrefix() {
        const QString path = QFileDialog::getExistingDirectory(
            this, "Wybierz katalog prefiksu Wine", prefixPath(),
            QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
        if (path.isEmpty()) return;
        settings_.setValue("winePrefix", path);
        status_->setToolTip("Prefiks Wine: " + path);
        status_->setText("Prefiks Wine ustawiony na: " + path);
    }

    void runExe() {
        const auto *item = entries_->currentItem();
        if (!item) {
            QMessageBox::information(this, "NativeD3D12", "Najpierw wybierz plik .exe.");
            return;
        }
        const QString wine = QStandardPaths::findExecutable("wine");
        if (wine.isEmpty()) {
            QMessageBox::critical(this, "Brak Wine",
                                  "Nie znaleziono polecenia wine. Zainstaluj Wine i spróbuj ponownie.");
            return;
        }

        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert("WINEPREFIX", prefixPath());
        QString moduleDirectory;
        const QString appDirectory = QCoreApplication::applicationDirPath();
        const QStringList candidates{
            appDirectory + "/wine_modules",
            QDir(appDirectory).filePath("../lib/natived3d12/wine")};
        for (const QString &candidate : candidates) {
            const QDir modules(candidate);
            if (QFileInfo::exists(modules.filePath("d3d12.dll.so")) &&
                QFileInfo::exists(modules.filePath("dxgi.dll.so"))) {
                moduleDirectory = modules.canonicalPath();
                break;
            }
        }
        if (!moduleDirectory.isEmpty()) {
            const QString existingPath = environment.value("WINEDLLPATH");
            environment.insert("WINEDLLPATH", moduleDirectory +
                                                   (existingPath.isEmpty() ? "" : ":" + existingPath));
            environment.insert("WINEDLLOVERRIDES",
                               "d3d9,d3d10,d3d10core,d3d11,d3d12core=;d3d12,dxgi=b");
        } else {
            // Until the modules are installed, disable Wine's graphics DLLs
            // rather than falling back to DXVK, VKD3D, or WineD3D.
            environment.insert("WINEDLLOVERRIDES",
                               "d3d9,d3d10,d3d10core,d3d11,d3d12,d3d12core,dxgi=");
        }
        auto *process = new QProcess(this);
        process->setProcessEnvironment(environment);
        process->setProgram(wine);
        process->setArguments({item->text()});
        connect(process, &QProcess::errorOccurred, this,
                [this, process](QProcess::ProcessError) {
                    status_->setText("Nie udało się uruchomić Wine: " + process->errorString());
                    process->deleteLater();
                });
        connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
                this, [this, process](int code, QProcess::ExitStatus) {
                    status_->setText("Wine zakończył proces (kod " + QString::number(code) +
                                     "). D3D12 nie jest jeszcze obsługiwane przez runtime.");
                    process->deleteLater();
                });
        process->start();
        status_->setText("Uruchamiam przez Wine w prefiksie: " + prefixPath() +
                         (moduleDirectory.isEmpty()
                              ? ". Moduły D3D/DXGI są wyłączone."
                              : ". D3D12/DXGI kieruję do NativeD3D12."));
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    Launcher launcher;
    launcher.show();
    return app.exec();
}
