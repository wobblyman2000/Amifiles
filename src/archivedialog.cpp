#include "archivedialog.h"
#include "theme.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QProgressBar>
#include <QPushButton>
#include <QFileInfo>
#include <QDir>
#include <QMessageBox>
#include <QProcess>
#include <QTimer>
#include <QDateTime>
#include <QApplication>
#include <QRegularExpression>

ArchiveDialog::ArchiveDialog(Mode mode, const QStringList& sourcePaths, const QString& currentDir, bool enablePassword, QWidget* parent)
    : QDialog(parent), m_mode(mode), m_sourcePaths(sourcePaths), m_currentDir(currentDir) {
    setWindowTitle("Create Archive");
    resize(500, 250);
    setupUI();
    if (enablePassword && m_chkPassword && m_txtPassword) {
        m_chkPassword->setChecked(true);
        m_txtPassword->setEnabled(true);
        m_txtPassword->setFocus();
    }
}

ArchiveDialog::ArchiveDialog(Mode mode, const QString& archivePath, const QString& currentDir, bool autoStart, bool extractToSubfolder, QWidget* parent)
    : QDialog(parent), m_mode(mode), m_archivePath(archivePath), m_currentDir(currentDir), m_autoStart(autoStart), m_extractToSubfolder(extractToSubfolder) {
    setWindowTitle("Extract Archive");
    resize(500, 200);
    setupUI();
    if (m_autoStart) {
        QTimer::singleShot(50, this, &ArchiveDialog::onStartClicked);
    }
}

ArchiveDialog::~ArchiveDialog() {
    if (m_process) {
        m_process->kill();
        m_process->waitForFinished();
    }
}

void ArchiveDialog::setupUI() {
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(15);
    mainLayout->setContentsMargins(20, 20, 20, 20);

    // Apply Catppuccin styling
    setStyleSheet(Theme::getStylesheet());

    m_lblTitle = new QLabel(this);
    m_lblTitle->setStyleSheet("font-size: 16px; font-weight: bold; color: #89b4fa;");
    mainLayout->addWidget(m_lblTitle);

    if (m_mode == ModeCreate) {
        m_lblTitle->setText("Create Compressed Archive");

        QFormLayout* form = new QFormLayout();
        form->setSpacing(10);

        m_txtTargetName = new QLineEdit(this);
        QString defaultName = "archive";
        if (!m_sourcePaths.isEmpty()) {
            QFileInfo firstInfo(m_sourcePaths.first());
            defaultName = firstInfo.completeBaseName();
        }
        m_txtTargetName->setText(defaultName);
        form->addRow("Archive Name:", m_txtTargetName);

        m_comboFormat = new QComboBox(this);
        m_comboFormat->addItems({".zip", ".7z", ".tar.gz", ".tar.xz", ".tar"});
        form->addRow("Format:", m_comboFormat);

        m_chkPassword = new QCheckBox("Password Protection", this);
        m_chkPassword->setStyleSheet("QCheckBox { color: #cdd6f4; }");
        form->addRow("", m_chkPassword);

        m_txtPassword = new QLineEdit(this);
        m_txtPassword->setEchoMode(QLineEdit::Password);
        m_txtPassword->setEnabled(false);
        form->addRow("Password:", m_txtPassword);

        auto updatePasswordUI = [this]() {
            QString fmt = m_comboFormat->currentText();
            bool encryptable = (fmt == ".zip" || fmt == ".7z");
            m_chkPassword->setEnabled(encryptable);
            m_txtPassword->setEnabled(encryptable && m_chkPassword->isChecked());
            if (!encryptable) {
                m_chkPassword->setChecked(false);
            }
        };

        connect(m_comboFormat, &QComboBox::currentTextChanged, this, updatePasswordUI);
        connect(m_chkPassword, &QCheckBox::toggled, this, updatePasswordUI);

        mainLayout->addLayout(form);
    } else {
        m_lblTitle->setText("Extract Archive");
        QFileInfo info(m_archivePath);
        QLabel* lblFile = new QLabel(QString("Source Archive: %1").arg(info.fileName()), this);
        lblFile->setStyleSheet("color: #a6e3a1; font-weight: bold;");
        mainLayout->addWidget(lblFile);

        QString targetExtractPath;
        if (m_extractToSubfolder) {
            QString archiveBaseName = info.completeBaseName();
            if (archiveBaseName.endsWith(".tar", Qt::CaseInsensitive)) {
                archiveBaseName.chop(4);
            }
            targetExtractPath = QDir(m_currentDir).filePath(archiveBaseName);
        } else {
            targetExtractPath = m_currentDir;
        }
        QLabel* lblDest = new QLabel(QString("Destination: %1").arg(QDir::toNativeSeparators(targetExtractPath)), this);
        mainLayout->addWidget(lblDest);

        m_chkPassword = new QCheckBox("Archive is Password Protected", this);
        m_chkPassword->setStyleSheet("QCheckBox { color: #cdd6f4; }");
        m_txtPassword = new QLineEdit(this);
        m_txtPassword->setEchoMode(QLineEdit::Password);
        m_txtPassword->setEnabled(false);

        if (!m_autoStart) {
            mainLayout->addWidget(m_chkPassword);

            QHBoxLayout* passRow = new QHBoxLayout();
            passRow->addWidget(new QLabel("Decryption Password:", this));
            passRow->addWidget(m_txtPassword);
            mainLayout->addLayout(passRow);

            connect(m_chkPassword, &QCheckBox::toggled, m_txtPassword, &QLineEdit::setEnabled);

            QHBoxLayout* actionRow = new QHBoxLayout();
            actionRow->addWidget(new QLabel("Post-Extraction:", this));
            m_comboPostAction = new QComboBox(this);
            m_comboPostAction->addItems({
                "Keep source archive intact",
                "Move source archive to Trash upon success",
                "Delete source archive permanently upon success"
            });
            actionRow->addWidget(m_comboPostAction);
            mainLayout->addLayout(actionRow);
        }
    }

    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_progressBar->setVisible(m_autoStart);
    mainLayout->addWidget(m_progressBar);

    m_lblStatus = new QLabel(this);
    m_lblStatus->setStyleSheet("color: #a6adc8;");
    if (m_autoStart) {
        m_lblStatus->setText("Initializing extraction...");
    }
    mainLayout->addWidget(m_lblStatus);

    QHBoxLayout* btnLayout = new QHBoxLayout();
    btnLayout->addStretch(1);

    m_btnAction = new QPushButton(m_mode == ModeCreate ? "Create" : "Extract", this);
    m_btnAction->setStyleSheet("QPushButton { background-color: #a6e3a1; color: #11111b; } QPushButton:hover { background-color: #94e2d5; }");
    connect(m_btnAction, &QPushButton::clicked, this, &ArchiveDialog::onStartClicked);

    m_btnCancel = new QPushButton("Cancel", this);
    connect(m_btnCancel, &QPushButton::clicked, this, &ArchiveDialog::onCancelClicked);

    if (!m_autoStart) {
        btnLayout->addWidget(m_btnAction);
    } else {
        m_btnAction->setVisible(false);
    }
    btnLayout->addWidget(m_btnCancel);
    mainLayout->addLayout(btnLayout);
}

void ArchiveDialog::onStartClicked() {
    if (m_mode == ModeCreate) {
        startCreation();
    } else if (m_mode == ModeExtract) {
        startExtraction();
    } else if (m_mode == ModeBatchCompress) {
        startBatchCompression();
    } else if (m_mode == ModeConvert) {
        startConversion();
    }
}

void ArchiveDialog::startBatchCompression() {
    if (m_sourcePaths.isEmpty()) {
        QMessageBox::warning(this, "Batch Compression", "No source paths selected.");
        return;
    }

    m_btnAction->setEnabled(false);
    m_progressBar->setVisible(true);

    int count = 0;
    int total = m_sourcePaths.size();

    for (int i = 0; i < total; ++i) {
        QString path = m_sourcePaths[i];
        QFileInfo fi(path);
        QString outName = fi.fileName() + ".zip";
        if (m_comboFormat && m_comboFormat->currentText().contains("Comic", Qt::CaseInsensitive)) {
            outName = fi.fileName() + ".cbz";
        }
        QString outPath = QDir(m_currentDir).filePath(outName);

        updateProgress(static_cast<int>((i * 100) / total), QString("Compressing %1...").arg(fi.fileName()));
        QApplication::processEvents();

        QProcess proc;
        proc.setWorkingDirectory(fi.absolutePath());
        proc.start("zip", { "-r", outPath, fi.fileName() });
        proc.waitForFinished(-1);
        count++;
    }

    updateProgress(100, QString("Completed batch compression of %1 items.").arg(count));
    QMessageBox::information(this, "Batch Compression", QString("Successfully created %1 archives.").arg(count));
    accept();
}

void ArchiveDialog::startConversion() {
    if (m_archivePath.isEmpty() || !QFile::exists(m_archivePath)) {
        QMessageBox::warning(this, "Convert Archive", "Invalid source archive file.");
        return;
    }

    m_btnAction->setEnabled(false);
    m_progressBar->setVisible(true);

    QFileInfo info(m_archivePath);
    QString tempDir = QDir::tempPath() + "/amifiles_conv_" + QString::number(QDateTime::currentMSecsSinceEpoch());
    QDir().mkpath(tempDir);

    updateProgress(20, "Extracting source archive...");
    QApplication::processEvents();

    QProcess extProc;
    if (info.suffix().toLower() == "rar" || info.suffix().toLower() == "cbr") {
        extProc.start("unrar", { "x", "-inul", m_archivePath, tempDir + "/" });
    } else {
        extProc.start("unzip", { m_archivePath, "-d", tempDir });
    }
    extProc.waitForFinished(-1);

    updateProgress(60, "Re-compressing to target format...");
    QApplication::processEvents();

    QString targetExt = ".cbz";
    if (m_comboFormat && m_comboFormat->currentText().contains("7z", Qt::CaseInsensitive)) {
        targetExt = ".7z";
    } else if (m_comboFormat && m_comboFormat->currentText().contains("zip", Qt::CaseInsensitive)) {
        targetExt = ".zip";
    }

    QString targetArchive = QDir(m_currentDir).filePath(info.completeBaseName() + targetExt);

    QProcess compProc;
    compProc.setWorkingDirectory(tempDir);
    if (targetExt == ".7z") {
        compProc.start("7z", { "a", targetArchive, "." });
    } else {
        compProc.start("zip", { "-r", targetArchive, "." });
    }
    compProc.waitForFinished(-1);

    QDir(tempDir).removeRecursively();

    updateProgress(100, "Archive conversion completed!");
    QMessageBox::information(this, "Archive Converted", QString("Successfully converted archive to:\n%1").arg(targetArchive));
    accept();
}

void ArchiveDialog::updateProgress(int percent, const QString& statusText) {
    if (m_progressBar) {
        m_progressBar->setValue(percent);
    }
    if (m_lblStatus) {
        m_lblStatus->setText(statusText);
    }
}

void ArchiveDialog::startExtraction() {
    if (m_archivePath.isEmpty() || !QFile::exists(m_archivePath)) {
        QMessageBox::warning(this, "Extraction Failed", "Invalid archive source file.");
        return;
    }

    m_processedFiles = 0;
    m_totalFiles = 0;

    QString ext = QFileInfo(m_archivePath).suffix().toLower();

    // Pre-calculate file count for zip and tar archives
    if (ext == "zip") {
        QProcess p;
        p.start("zipinfo", {"-1", m_archivePath});
        if (p.waitForFinished(2000)) {
            QString out = QString::fromLocal8Bit(p.readAllStandardOutput());
            m_totalFiles = out.split('\n', Qt::SkipEmptyParts).size();
        }
    } else if (ext == "tar" || m_archivePath.endsWith(".tar.gz") || m_archivePath.endsWith(".tgz") || m_archivePath.endsWith(".tar.xz") || m_archivePath.endsWith(".tar.bz2")) {
        QProcess p;
        if (m_archivePath.endsWith(".tar.gz") || m_archivePath.endsWith(".tgz")) {
            p.start("tar", {"-tzf", m_archivePath});
        } else if (m_archivePath.endsWith(".tar.xz")) {
            p.start("tar", {"-tJf", m_archivePath});
        } else if (m_archivePath.endsWith(".tar.bz2")) {
            p.start("tar", {"-tjf", m_archivePath});
        } else {
            p.start("tar", {"-tf", m_archivePath});
        }
        if (p.waitForFinished(2000)) {
            QString out = QString::fromLocal8Bit(p.readAllStandardOutput());
            m_totalFiles = out.split('\n', Qt::SkipEmptyParts).size();
        }
    }

    m_btnAction->setText("Extracting...");
    m_btnAction->setEnabled(false);
    m_progressBar->setVisible(true);
    if (m_totalFiles > 0) {
        m_progressBar->setRange(0, m_totalFiles);
        m_progressBar->setValue(0);
    } else {
        m_progressBar->setRange(0, 100);
        m_progressBar->setValue(0);
    }
    m_lblStatus->setText("Extracting files...");
    m_isRunning = true;

    QString targetExtractDir;
    if (m_extractToSubfolder) {
        QFileInfo archiveInfo(m_archivePath);
        QString archiveBaseName = archiveInfo.completeBaseName();
        if (archiveBaseName.endsWith(".tar", Qt::CaseInsensitive)) {
            archiveBaseName.chop(4);
        }
        targetExtractDir = QDir(m_currentDir).filePath(archiveBaseName);
    } else {
        targetExtractDir = m_currentDir;
    }
    QDir().mkpath(targetExtractDir);

    m_process = new QProcess(this);
    m_process->setWorkingDirectory(targetExtractDir);

    connect(m_process, &QProcess::readyReadStandardOutput, this, &ArchiveDialog::onProcessReadyRead);
    connect(m_process, &QProcess::readyReadStandardError, this, &ArchiveDialog::onProcessReadyRead);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            onProcessFinished(-1, QProcess::CrashExit);
        }
    });
    connect(m_process, &QProcess::finished, this, &ArchiveDialog::onProcessFinished);

    if (m_archivePath.endsWith(".tar.gz") || m_archivePath.endsWith(".tgz")) {
        m_process->start("tar", {"-xzvf", m_archivePath, "-C", targetExtractDir});
    } else if (m_archivePath.endsWith(".tar.xz")) {
        m_process->start("tar", {"-xJvf", m_archivePath, "-C", targetExtractDir});
    } else if (m_archivePath.endsWith(".tar.bz2")) {
        m_process->start("tar", {"-xjvf", m_archivePath, "-C", targetExtractDir});
    } else if (ext == "tar") {
        m_process->start("tar", {"-xvf", m_archivePath, "-C", targetExtractDir});
    } else if (ext == "zip") {
        if (m_chkPassword->isChecked() && !m_txtPassword->text().isEmpty()) {
            m_process->start("unzip", {"-P", m_txtPassword->text(), "-o", m_archivePath, "-d", targetExtractDir});
        } else {
            m_process->start("unzip", {"-o", m_archivePath, "-d", targetExtractDir});
        }
    } else if (ext == "7z" || ext == "iso" || ext == "img" || ext == "rar") {
        QStringList args;
        args << "x";
        if (m_chkPassword->isChecked() && !m_txtPassword->text().isEmpty()) {
            args << QString("-p%1").arg(m_txtPassword->text());
        }
        args << m_archivePath << QString("-o%1").arg(targetExtractDir) << "-y" << "-bsp1";
        m_process->start("7z", args);
    } else if (ext == "d64") {
        QProcess listProc;
        listProc.start("c1541", {"-attach", m_archivePath, "-list"});
        if (!listProc.waitForFinished(15000) || listProc.exitStatus() != QProcess::NormalExit || listProc.exitCode() != 0) {
            onProcessFinished(-1, QProcess::CrashExit);
            return;
        }
        QString out = QString::fromUtf8(listProc.readAllStandardOutput());
        QRegularExpression re("\"([^\"]+)\"");
        QRegularExpressionMatchIterator it = re.globalMatch(out);
        bool anyFailed = false;
        while (it.hasNext()) {
            QString entryName = it.next().captured(1).trimmed();
            if (entryName.isEmpty() || entryName.contains('/') || entryName.contains('\\') || entryName == "." || entryName == "..") {
                continue;
            }
            QString destFile = QDir(targetExtractDir).filePath(entryName);
            QProcess readProc;
            readProc.start("c1541", {"-attach", m_archivePath, "-read", entryName, destFile});
            if (!readProc.waitForFinished(15000) || readProc.exitStatus() != QProcess::NormalExit || readProc.exitCode() != 0) {
                anyFailed = true;
            }
        }
        onProcessFinished(anyFailed ? 1 : 0, QProcess::NormalExit);
        return;
    } else if (ext == "adf") {
        m_process->start("xdftool", { m_archivePath, "unpack", targetExtractDir });
    } else {
        m_process->start("tar", {"-xvf", m_archivePath, "-C", targetExtractDir});
    }
}

void ArchiveDialog::startCreation() {
    QString targetName = m_txtTargetName->text().trimmed();
    if (targetName.isEmpty()) {
        QMessageBox::warning(this, "Input Required", "Please enter a name for the archive.");
        return;
    }

    QString format = m_comboFormat->currentText();
    QString archiveFileName = targetName + format;
    m_archivePath = QDir(m_currentDir).filePath(archiveFileName);

    if (QFile::exists(m_archivePath)) {
        auto reply = QMessageBox::question(this, "File Exists", 
            QString("An archive named '%1' already exists. Overwrite?").arg(archiveFileName),
            QMessageBox::Yes | QMessageBox::No);
        if (reply != QMessageBox::Yes) return;
        QFile::remove(m_archivePath);
    }

    m_processedFiles = 0;
    m_totalFiles = m_sourcePaths.size();

    m_btnAction->setText("Compressing...");
    m_btnAction->setEnabled(false);
    m_txtTargetName->setEnabled(false);
    m_comboFormat->setEnabled(false);
    m_progressBar->setVisible(true);
    if (m_totalFiles > 0) {
        m_progressBar->setRange(0, m_totalFiles);
        m_progressBar->setValue(0);
    } else {
        m_progressBar->setRange(0, 100);
        m_progressBar->setValue(0);
    }
    m_lblStatus->setText("Creating archive...");
    m_isRunning = true;

    m_process = new QProcess(this);
    m_process->setWorkingDirectory(m_currentDir);

    connect(m_process, &QProcess::readyReadStandardOutput, this, &ArchiveDialog::onProcessReadyRead);
    connect(m_process, &QProcess::readyReadStandardError, this, &ArchiveDialog::onProcessReadyRead);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            onProcessFinished(-1, QProcess::CrashExit);
        }
    });
    connect(m_process, &QProcess::finished, this, &ArchiveDialog::onProcessFinished);

    // Collect relative paths for clean tar/zip structures
    QStringList relativePaths;
    for (const QString& path : m_sourcePaths) {
        relativePaths << QDir(m_currentDir).relativeFilePath(path);
    }

    if (format == ".zip") {
        QStringList args;
        if (m_chkPassword->isChecked() && !m_txtPassword->text().isEmpty()) {
            args << "-r" << "-P" << m_txtPassword->text() << m_archivePath << "--" << relativePaths;
        } else {
            args << "-r" << m_archivePath << "--" << relativePaths;
        }
        m_process->start("zip", args);
    } else if (format == ".7z") {
        QStringList args;
        args << "a" << "-bsp1";
        if (m_chkPassword->isChecked() && !m_txtPassword->text().isEmpty()) {
            args << QString("-p%1").arg(m_txtPassword->text()) << "-mhe=on";
        }
        args << "--" << m_archivePath << relativePaths;
        m_process->start("7z", args);
    } else if (format == ".tar.gz") {
        QStringList args;
        args << "-czvf" << m_archivePath << "--" << relativePaths;
        m_process->start("tar", args);
    } else if (format == ".tar.xz") {
        QStringList args;
        args << "-cJvf" << m_archivePath << "--" << relativePaths;
        m_process->start("tar", args);
    } else if (format == ".tar") {
        QStringList args;
        args << "-cvf" << m_archivePath << "--" << relativePaths;
        m_process->start("tar", args);
    }
}

void ArchiveDialog::onProcessReadyRead() {
    if (!m_process) return;

    QString output = QString::fromLocal8Bit(m_process->readAllStandardOutput());
    QString err = QString::fromLocal8Bit(m_process->readAllStandardError());

    QString text = output.isEmpty() ? err : output;
    
    // 1. Parse percentages for 7z (both create and extract)
    QRegularExpression rePercent(R"(\b(\d+)%)");
    QRegularExpressionMatchIterator itPercent = rePercent.globalMatch(text);
    int maxPercent = -1;
    while (itPercent.hasNext()) {
        QRegularExpressionMatch match = itPercent.next();
        int val = match.captured(1).toInt();
        if (val > maxPercent) {
            maxPercent = val;
        }
    }
    if (maxPercent != -1) {
        m_progressBar->setRange(0, 100);
        m_progressBar->setValue(maxPercent);
    }

    // 2. Parse file-by-file progress for zip, unzip, and tar
    QStringList lines = text.split('\n', Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        QString trimmed = line.trimmed();
        bool isFileProcessed = false;

        if (m_mode == ModeExtract) {
            // unzip outputs lines starting with inflating:, creating:, extracting:
            if (trimmed.startsWith("inflating:") || trimmed.startsWith("creating:") || trimmed.startsWith("extracting:")) {
                isFileProcessed = true;
            }
            // tar outputs file name lines in verbose mode
            else if (!trimmed.isEmpty() && !trimmed.startsWith("tar:") && !trimmed.contains("Warning") && m_archivePath.contains("tar")) {
                isFileProcessed = true;
            }
        } else { // ModeCreate
            // zip outputs lines starting with adding: or copying:
            if (trimmed.startsWith("adding:") || trimmed.startsWith("copying:")) {
                isFileProcessed = true;
            }
            // tar outputs file name lines in verbose mode
            else if (!trimmed.isEmpty() && !trimmed.startsWith("tar:") && !trimmed.contains("Warning") && !trimmed.contains("compressing")) {
                isFileProcessed = true;
            }
        }

        if (isFileProcessed && m_totalFiles > 0) {
            m_processedFiles++;
            if (m_processedFiles <= m_totalFiles) {
                m_progressBar->setValue(m_processedFiles);
            }
        }
    }

    if (!lines.isEmpty()) {
        QString lastLine = lines.last().trimmed();
        if (lastLine.length() > 60) {
            lastLine = "..." + lastLine.right(60);
        }
        m_lblStatus->setText(lastLine);
    }
}

void ArchiveDialog::onProcessFinished(int exitCode, QProcess::ExitStatus status) {
    m_isRunning = false;
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(100);

    if (status == QProcess::NormalExit && exitCode == 0) {
        m_lblStatus->setText("Operation completed successfully!");
        if (m_mode == ModeExtract && m_comboPostAction) {
            int actionIdx = m_comboPostAction->currentIndex();
            if (actionIdx == 1) { // Move to Trash
                bool trashed = QFile::moveToTrash(m_archivePath);
                if (trashed) {
                    QMessageBox::information(this, "Success", "Archive extracted and original archive moved to Trash successfully.");
                } else {
                    QMessageBox::warning(this, "Warning", "Archive extracted successfully, but original archive could not be moved to Trash.");
                }
            } else if (actionIdx == 2) { // Permanent Delete
                bool removed = QFile::remove(m_archivePath);
                if (removed) {
                    QMessageBox::information(this, "Success", "Archive extracted and original archive deleted permanently.");
                } else {
                    QMessageBox::warning(this, "Warning", "Archive extracted successfully, but original archive could not be deleted.");
                }
            } else {
                if (!m_autoStart) {
                    QMessageBox::information(this, "Success", "Archive operation finished successfully.");
                }
            }
        } else {
            if (!m_autoStart) {
                QMessageBox::information(this, "Success", "Archive operation finished successfully.");
            }
        }
        accept();
    } else {
        m_lblStatus->setText("Operation failed.");
        QMessageBox::critical(this, "Failed", "Archive operation encountered errors. Make sure utility packages are installed.");
        reject();
    }
}

void ArchiveDialog::onCancelClicked() {
    if (m_isRunning && m_process) {
        m_process->kill();
        m_process->waitForFinished();
    }
    reject();
}
