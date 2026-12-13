#include "mainwindow.h"
#include "tagmanager.h"
#include <QDirIterator>
#include <QThread>
#include <QSystemTrayIcon>
#include <iostream>
#include "copyqueue.h"
#include "theme.h"
#include "favoritesmanager.h"
#include "syncscheduler.h"
#include "bulkrename.h"
#include "consolepanel.h"
#include "foldersync.h"
#include "folderintegritydialog.h"
#include "filehistorydialog.h"
#include "fileassociationsdialog.h"
#include "batchtouchdialog.h"
#include "filesplitterdialog.h"
#include "metadatainspectorsidebar.h"
#include "dupfinder.h"
#include "helpdialog.h"
#include "spaceanalyzer.h"
#include "terminalpanel.h"
#include "keybindingseditor.h"
#include "checksumdialog.h"
#include "shreddialog.h"
#include "searchdialog.h"
#include "remotemountdialog.h"
#include "screengrabdialog.h"
#include "advancedtageditordialog.h"
#include "cloudmountdialog.h"
#include "filediffdialog.h"
#include "imageconverterdialog.h"
#include "agestylingdialog.h"
#include "autoorganizerdialog.h"
#include "folderlayoutdialog.h"
#include "folderimagerenamerdialog.h"
#include "toolbareditordialog.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include "remotemountmanager.h"
#include "processmanagerdialog.h"
#include "vaultdialog.h"
#include "preferencesdialog.h"
#include "iconpickerdialog.h"
#include "version.h"
#include "texteditordialog.h"
#include "themestudiodialog.h"
#include "smartcollectiondialog.h"
#include <QMenuBar>
#include <QStorageInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QToolBar>
#include <QStandardPaths>
#include <QApplication>
#include <QStyle>
#include <QToolTip>
#include <QMessageBox>
#include <QMouseEvent>
#include <QDrag>
#include <QMimeData>
#include <QAudioOutput>
#include <QDebug>
#include <QDir>
#include <QDateTime>
#include <QTimeZone>
#include <QRandomGenerator>
#include <QTimer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QProgressDialog>
#include <QUuid>
#include <QtEndian>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QListWidget>
#include <QStatusBar>
#include <QFileDialog>
#include <QInputDialog>
#include <QResizeEvent>

#include "custombuttondialog.h"



bool MainWindow::isBuiltinPlayerDoubleclickActive() const {
    if (m_hasActiveFolderRule && (m_activeFolderRule.overrideBuiltinPlayerDoubleclick || m_activeFolderRule.name.toLower() == "default")) {
        return m_activeFolderRule.builtinPlayerDoubleclick;
    }
    QSettings settings("Amifiles", "Amifiles");
    return settings.value("preferences/builtin_player_doubleclick", false).toBool();
}

void MainWindow::setBuiltinPlayerDoubleclickActive(bool active) {
    if (m_hasActiveFolderRule && m_activeFolderRule.overrideBuiltinPlayerDoubleclick) {
        m_activeFolderRule.builtinPlayerDoubleclick = active;
        saveFolderRules();
    }
    
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("preferences/builtin_player_doubleclick", active);
    
    emit builtinPlayerDoubleclickChanged(active);
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    m_isInitializing = true;
    setWindowTitle("Amifiles - File Manager");
    resize(1200, 800);

    // Apply global modern theme
    qApp->setStyleSheet(Theme::getStylesheet());

    // Initialize layout components
    setupActions();
    setupCentralWidget();
    loadKeybindings();
    applyKeybindings();
    setupMenus();
    setupToolbars();

    // Connect favorites changes to keep menu and sidebar updated
    connect(&FavoritesManager::instance(), &FavoritesManager::favoritesChanged,
            this, &MainWindow::updateFavoritesMenu);
    connect(&FavoritesManager::instance(), &FavoritesManager::favoritesChanged,
            this, &MainWindow::refreshFavoritesSidebar);
    updateFavoritesMenu();

    // Start background sync scheduler and link notifications
    connect(&SyncScheduler::instance(), &SyncScheduler::syncStarted, this, [this](const QString& jobName) {
        statusBar()->showMessage(QString("Backup Sync '%1' started...").arg(jobName), 4000);
    });
    connect(&SyncScheduler::instance(), &SyncScheduler::syncFinished, this, [this](const QString& jobName, bool success) {
        statusBar()->showMessage(QString("Backup Sync '%1' completed: %2")
                                 .arg(jobName)
                                 .arg(success ? "SUCCESS" : "FAILED"), 5000);
    });
    SyncScheduler::instance().start();

    // Start background Auto-Organizer Rules scheduler (runs every 30 seconds)
    QTimer* organizerTimer = new QTimer(this);
    connect(organizerTimer, &QTimer::timeout, this, []() {
        AutoOrganizerDialog::executeRules();
    });
    organizerTimer->start(30000); // 30 seconds

    // Load custom buttons & build custom toolbar
    loadCustomButtons();
    rebuildCustomToolBar();

    // Load drives menu & toolbar visibility from settings
    QSettings settings("Amifiles", "Amifiles");
    bool dualPaneVisible = settings.value("preferences/dual_pane", true).toBool();
    m_actToggleDualPane->setChecked(dualPaneVisible);
    m_isDualPane = dualPaneVisible;
    if (m_rightTabWidget) m_rightTabWidget->setVisible(dualPaneVisible);

    bool drivesMenuVisible = settings.value("drives/menu_visible", true).toBool();
    bool drivesToolbarVisible = settings.value("drives/toolbar_visible", true).toBool();

    m_actToggleDrivesMenu->setChecked(drivesMenuVisible);
    m_menuDrives->menuAction()->setVisible(drivesMenuVisible);

    m_actToggleDrivesToolbar->setChecked(drivesToolbarVisible);
    if (m_tbDrives) m_tbDrives->setVisible(drivesToolbarVisible);

    bool centerOpsVisible = settings.value("layout/center_ops_visible", true).toBool();
    m_actToggleCenterOps->setChecked(centerOpsVisible);
    if (m_tbCenterOps) m_tbCenterOps->setVisible(centerOpsVisible && m_isDualPane);

    bool favoritesSidebarVisible = settings.value("favorites/sidebar_visible", false).toBool();
    m_actToggleFavoritesSidebar->setChecked(favoritesSidebarVisible);
    m_sidebarTabWidget->setVisible(favoritesSidebarVisible);

    bool previewMuted = settings.value("preview/muted", false).toBool();
    m_actMutePreview->setChecked(previewMuted);
    if (m_previewPanel) {
        m_previewPanel->setMuted(previewMuted);
    }

    bool archiveNav = settings.value("preferences/archive_nav", true).toBool();
    m_actToggleArchiveNav->setChecked(archiveNav);

    bool archiveWrite = settings.value("preferences/archive_write", false).toBool();
    m_actToggleArchiveWrite->setChecked(archiveWrite);

    bool horizontalSplit = settings.value("preferences/horizontal_split", false).toBool();
    m_actToggleHorizontalSplit->setChecked(horizontalSplit);
    onToggleHorizontalSplit(horizontalSplit);

    bool casingOverlays = settings.value("preferences/casing_overlays", true).toBool();
    m_actToggleCasingOverlays->setChecked(casingOverlays);

    bool syncScroll = settings.value("preferences/sync_scroll", false).toBool();
    m_actToggleSyncScroll->setChecked(syncScroll);

    bool showHidden = settings.value("preferences/show_hidden_files", false).toBool();
    m_actShowHiddenFiles->setChecked(showHidden);

    bool showAudioCover = settings.value("preview/show_audio_cover_art", true).toBool();
    m_actShowAudioCoverArt->setChecked(showAudioCover);

    bool showSpectrum = settings.value("preview/show_spectrum_visualizer", true).toBool();
    m_actToggleSpectrum->setChecked(showSpectrum);
    if (m_previewPanel) {
        m_previewPanel->setSpectrumVisualizerVisible(showSpectrum);
    }

    bool consoleVisible = settings.value("console/visible", true).toBool();
    m_actToggleConsole->setChecked(consoleVisible);
    if (m_bottomTabWidget) {
        m_bottomTabWidget->setVisible(consoleVisible);
    }

    // Load individual filter elements visibility from settings
    bool leftFilterTextVisible = settings.value("left_panel/filter_text_visible", true).toBool();
    bool leftCategoryVisible = settings.value("left_panel/category_buttons_visible", true).toBool();
    bool rightFilterTextVisible = settings.value("right_panel/filter_text_visible", true).toBool();
    bool rightCategoryVisible = settings.value("right_panel/category_buttons_visible", true).toBool();

    m_actLeftShowFilterText->setChecked(leftFilterTextVisible);
    if (leftPanel()) leftPanel()->setFilterTextBarVisible(leftFilterTextVisible);

    m_actLeftShowCategoryButtons->setChecked(leftCategoryVisible);
    if (leftPanel()) leftPanel()->setCategoryButtonsVisible(leftCategoryVisible);

    m_actRightShowFilterText->setChecked(rightFilterTextVisible);
    if (rightPanel()) rightPanel()->setFilterTextBarVisible(rightFilterTextVisible);

    m_actRightShowCategoryButtons->setChecked(rightCategoryVisible);
    if (rightPanel()) rightPanel()->setCategoryButtonsVisible(rightCategoryVisible);

    // Initial populate of drives and custom menus
    updateDrivesList();
    rebuildCustomMenus();

    // Default active panel is Left
    onPanelActivated(leftPanel());

    // Load folder rules first to determine if we should restore custom folder layout state
    loadFolderRules();

    bool bypassRules = settings.value("preferences/bypass_folder_rules", false).toBool();
    if (m_actBypassFolderProfiles) {
        m_actBypassFolderProfiles->setChecked(bypassRules);
    }

    FolderLayoutRule matchedRule;
    bool foundMatch = false;
    if (m_activePanel && !bypassRules) {
        QString startingPath = m_activePanel->currentPath();
        for (const auto& r : m_folderRules) {
            if (!r.autoApply) continue;
            if (r.ruleType == "Path" && r.value == startingPath) {
                matchedRule = r;
                foundMatch = true;
                break;
            }
        }
        if (!foundMatch) {
            QString category = detectFolderCategory(startingPath);
            if (!category.isEmpty()) {
                for (const auto& r : m_folderRules) {
                    if (!r.autoApply) continue;
                    if (r.ruleType == "Category" && r.value == category) {
                        matchedRule = r;
                        foundMatch = true;
                        break;
                    }
                }
            }
        }
        if (!foundMatch) {
            for (const auto& r : m_folderRules) {
                if (r.name.toLower() == "default") {
                    matchedRule = r;
                    foundMatch = true;
                    break;
                }
            }
        }
    }

    // Determine state to restore
    bool autoSaveLayout = settings.value("layout/auto_save", false).toBool();
    if (m_actAutoSaveLayout) {
        m_actAutoSaveLayout->setChecked(autoSaveLayout);
    }

    QByteArray stateToRestore;
    if (foundMatch && !matchedRule.windowState.isEmpty()) {
        stateToRestore = matchedRule.windowState;
    } else {
        stateToRestore = settings.value("window/state").toByteArray();
    }

    if (autoSaveLayout || settings.contains("window/geometry")) {
        QByteArray geom = settings.value("window/geometry").toByteArray();
        if (!geom.isEmpty()) {
            restoreGeometry(geom);
        }
        if (!stateToRestore.isEmpty()) {
            restoreState(stateToRestore);
            onActivePanelViewModeChanged();
        }
    }

    bool zenActive = settings.value("preferences/zen_mode", false).toBool();
    setZenMode(zenActive);

    // Apply remaining folder profile options (skipping redundant restoreState)
    if (m_activePanel) {
        applyFolderRules(m_activePanel->currentPath());
    }

    onActivePanelViewModeChanged();
    m_isInitializing = false;

    QTimer::singleShot(200, this, [this]() {
        if (m_activePanel) {
            applyFolderRules(m_activePanel->currentPath());
            onActivePanelViewModeChanged();
            apply5050Layouts();
        }
    });

    updateWidgetStylesheets();
    updateTooltips();
}

void MainWindow::setupCentralWidget() {
    QSplitter* mainVSplitter = new QSplitter(Qt::Vertical, this);
    mainVSplitter->setHandleWidth(4);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setHandleWidth(4);

    m_sidebarTabWidget = new QTabWidget(this);
    m_sidebarTabWidget->setStyleSheet(
        "QTabWidget::pane { border: 1px solid #313244; background-color: #1e1e2e; border-radius: 6px; }"
        "QTabBar::tab { background-color: #181825; color: #a6adc8; padding: 6px 10px; border-top-left-radius: 4px; border-top-right-radius: 4px; }"
        "QTabBar::tab:selected { background-color: #313244; color: #cdd6f4; }"
    );

    m_favoritesSidebar = new QListWidget(m_sidebarTabWidget);
    m_favoritesSidebar->setStyleSheet(
        "QListWidget { background-color: #181825; color: #cdd6f4; border: none; padding: 4px; }"
        "QListWidget::item { padding: 6px 8px; border-radius: 4px; color: #cdd6f4; }"
        "QListWidget::item:hover { background-color: #313244; color: #f5c2e7; }"
        "QListWidget::item:selected { background-color: #89b4fa; color: #11111b; font-weight: bold; }"
    );
    connect(m_favoritesSidebar, &QListWidget::itemClicked, this, &MainWindow::onFavoritesSidebarClicked);

    m_recentsSidebar = new QListWidget(m_sidebarTabWidget);
    m_recentsSidebar->setStyleSheet(m_favoritesSidebar->styleSheet());
    connect(m_recentsSidebar, &QListWidget::itemClicked, this, &MainWindow::onFavoritesSidebarClicked);

    m_filtersSidebar = new QListWidget(m_sidebarTabWidget);
    m_filtersSidebar->setStyleSheet(m_favoritesSidebar->styleSheet());

    // Add preset quick filters
    m_filtersSidebar->addItem("Show All Files");
    m_filtersSidebar->addItem("Large Files (> 100 MB)");
    m_filtersSidebar->addItem("Medium Files (1 - 100 MB)");
    m_filtersSidebar->addItem("Small Files (< 1 MB)");
    m_filtersSidebar->addItem("Modified Today");
    m_filtersSidebar->addItem("Modified This Week");
    m_filtersSidebar->addItem("Modified This Month");
    connect(m_filtersSidebar, &QListWidget::itemClicked, this, &MainWindow::onQuickFilterSidebarClicked);

    m_tagsSidebar = new QListWidget(m_sidebarTabWidget);
    m_tagsSidebar->setStyleSheet(m_favoritesSidebar->styleSheet());
    connect(m_tagsSidebar, &QListWidget::itemClicked, this, &MainWindow::onTagsSidebarClicked);

    m_sidebarTabWidget->addTab(m_favoritesSidebar, "Bookmarks");
    m_sidebarTabWidget->addTab(m_recentsSidebar, "Recents");
    m_sidebarTabWidget->addTab(m_filtersSidebar, "Filters");
    m_sidebarTabWidget->addTab(m_tagsSidebar, "Tags");

    refreshTagsSidebar();

    m_leftTabWidget = new QTabWidget(this);
    m_leftTabWidget->setObjectName("leftTabWidget");
    m_leftTabWidget->setTabsClosable(true);
    m_leftTabWidget->setMovable(true);
    m_leftTabWidget->setStyleSheet(
        "QTabWidget::pane { border: 1px solid #313244; background-color: #1e1e2e; }"
        "QTabBar::tab { background-color: #181825; color: #a6adc8; border: 1px solid #313244; border-bottom: none; padding: 6px 12px; border-top-left-radius: 4px; border-top-right-radius: 4px; }"
        "QTabBar::tab:selected { background-color: #1e1e2e; color: #cdd6f4; border-color: #313244; }"
        "QTabBar::tab:hover { background-color: #313244; color: #cdd6f4; }"
    );

    m_rightTabWidget = new QTabWidget(this);
    m_rightTabWidget->setObjectName("rightTabWidget");
    m_rightTabWidget->setTabsClosable(true);
    m_rightTabWidget->setMovable(true);
    m_rightTabWidget->setStyleSheet(m_leftTabWidget->styleSheet());

    m_previewPanel = new PreviewPanel(this);
    m_previewPanel->setZenMode(m_zenMode);
    connect(m_previewPanel, &PreviewPanel::spectrumVisualizerToggled, this, &MainWindow::onToggleSpectrum);
    connect(m_previewPanel, &PreviewPanel::tagsChanged, this, [this](const QString&) {
        // Refresh active panel to show modified tags
        if (m_activePanel) m_activePanel->refresh();
    });
    connect(m_previewPanel, &PreviewPanel::fileSaved, this, &MainWindow::onPreviewFileSaved);
    connect(m_previewPanel, &PreviewPanel::builtinPlayerDoubleclickToggled, this, &MainWindow::setBuiltinPlayerDoubleclickActive);
    connect(this, &MainWindow::builtinPlayerDoubleclickChanged, m_previewPanel, &PreviewPanel::setBuiltinPlayerDoubleclickActive);
    connect(m_previewPanel, &PreviewPanel::fullscreenExited, this, [this]() {
        QSettings settings("Amifiles", "Amifiles");
        bool continuePlayback = settings.value("preview/continue_playback_on_fullscreen_exit", true).toBool();
        if (!continuePlayback) {
            if (m_actTogglePreview && !m_actTogglePreview->isChecked()) {
                m_previewPanel->clearPreview();
            }
        }
        if (m_activePanel) {
            m_activePanel->setFocus();
            m_activePanel->focusFirstItemInActiveView();
        }
    });

    m_previewDock = new QDockWidget("File Preview Panel", this);
    m_previewDock->setObjectName("previewDockWidget");
    m_previewDock->setWidget(m_previewPanel);
    m_previewDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::TopDockWidgetArea | Qt::BottomDockWidgetArea);
    m_previewDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
    addDockWidget(Qt::RightDockWidgetArea, m_previewDock);



    connect(m_previewPanel, &PreviewPanel::playlistChanged, this, &MainWindow::syncFullscreenQueue);
    connect(m_previewPanel, &PreviewPanel::shuffleStateChanged, this, &MainWindow::onShuffleStateChanged);
    connect(m_previewPanel, &PreviewPanel::repeatStateChanged, this, &MainWindow::onRepeatStateChanged);

    m_previewDock->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_previewDock, &QDockWidget::customContextMenuRequested, this, &MainWindow::onPreviewDockContextMenu);

    connect(m_previewDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        m_showPreview = visible;
        m_actTogglePreview->setChecked(visible);
        if (!visible && m_previewPanel && m_previewPanel->player()) {
            m_previewPanel->player()->pause();
        }
        if (visible && m_previewPanel) {
            m_previewPanel->update();
            m_previewPanel->repaint();
            QMetaObject::invokeMethod(m_previewPanel, "updateGeometry");
        }
        updateMiniPlayer();
    });

    m_inspectorSidebar = new MetadataInspectorSidebar(this);
    m_inspectorDock = new QDockWidget("🔍 Inspector & POSIX Permissions", this);
    m_inspectorDock->setObjectName("inspectorDockWidget");
    m_inspectorDock->setWidget(m_inspectorSidebar);
    m_inspectorDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_inspectorDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
    addDockWidget(Qt::RightDockWidgetArea, m_inspectorDock);
    tabifyDockWidget(m_previewDock, m_inspectorDock);
    m_inspectorDock->setVisible(false);

    connect(m_inspectorSidebar, &MetadataInspectorSidebar::filePermissionsChanged, this, [this]() {
        if (m_activePanel) m_activePanel->refresh();
    });

    // Add first tabs
    createTab(m_leftTabWidget, "smart://home");
    createTab(m_rightTabWidget, "smart://home");

    m_tbCenterOps = new QFrame(this);
    m_tbCenterOps->setObjectName("centerOpsBarWidget");
    m_tbCenterOps->setFrameShape(QFrame::NoFrame);
    m_tbCenterOps->setStyleSheet("background-color: #11111b; border: 1px solid #313244; border-radius: 4px;");
    m_tbCenterOps->setFixedWidth(38);
    
    QBoxLayout* centerLayout = new QBoxLayout(QBoxLayout::TopToBottom, m_tbCenterOps);
    centerLayout->setContentsMargins(4, 8, 4, 8);
    centerLayout->setSpacing(8);
    centerLayout->setAlignment(Qt::AlignTop);

    auto createBarButton = [this](QAction* act) -> QToolButton* {
        QToolButton* btn = new QToolButton(m_tbCenterOps);
        btn->setDefaultAction(act);
        if (act) {
            btn->setIcon(act->icon());
            btn->setToolTip(act->text() + (act->shortcut().isEmpty() ? "" : " (" + act->shortcut().toString() + ")"));
        }
        btn->setFixedSize(30, 30);
        btn->setIconSize(QSize(20, 20));
        btn->setToolButtonStyle(Qt::ToolButtonIconOnly);
        btn->setStyleSheet(
            "QToolButton { background-color: #1e1e2e; border: 1px solid #45475a; border-radius: 4px; padding: 2px; color: #89b4fa; }"
            "QToolButton:hover { background-color: #313244; color: #a6e3a1; }"
        );
        return btn;
    };

    centerLayout->addWidget(createBarButton(m_actCopy));
    centerLayout->addWidget(createBarButton(m_actMoveToSibling));
    centerLayout->addWidget(createBarButton(m_actCut));
    centerLayout->addWidget(createBarButton(m_actPaste));

    m_tbCenterOpsSeparator = new QFrame(m_tbCenterOps);
    m_tbCenterOpsSeparator->setFrameShape(QFrame::HLine);
    m_tbCenterOpsSeparator->setFrameShadow(QFrame::Sunken);
    m_tbCenterOpsSeparator->setStyleSheet("background-color: #45475a; max-height: 1px;");
    centerLayout->addWidget(m_tbCenterOpsSeparator);

    centerLayout->addWidget(createBarButton(m_actDelete));
    centerLayout->addWidget(createBarButton(m_actRename));
    centerLayout->addWidget(createBarButton(m_actRefresh));

    m_dualSplitter = new QSplitter(Qt::Horizontal, this);
    m_dualSplitter->setHandleWidth(4);
    m_dualSplitter->addWidget(m_leftTabWidget);
    m_dualSplitter->addWidget(m_tbCenterOps);
    m_tbCenterOps->setVisible(m_actToggleCenterOps->isChecked() && m_isDualPane);
    m_dualSplitter->addWidget(m_rightTabWidget);
    m_dualSplitter->setStretchFactor(0, 1);
    m_dualSplitter->setStretchFactor(1, 0);
    m_dualSplitter->setStretchFactor(2, 1);

    m_splitter->addWidget(m_sidebarTabWidget);
    m_splitter->addWidget(m_dualSplitter);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);

    m_splitter->setSizes({160, 1040});

    m_bottomTabWidget = new QTabWidget(this);
    m_bottomTabWidget->setTabPosition(QTabWidget::South);
    m_bottomTabWidget->setStyleSheet(
        "QTabWidget::pane { border: 1px solid #313244; background-color: #11111b; }"
        "QTabBar::tab { background-color: #181825; color: #a6adc8; border: 1px solid #313244; padding: 4px 10px; }"
        "QTabBar::tab:selected { background-color: #11111b; color: #cdd6f4; }"
    );

    m_consolePanel = new ConsolePanel(this);
    m_bottomTabWidget->addTab(m_consolePanel, "Command Output Console");

    m_terminalPanel = new TerminalPanel(this);
    m_terminalPanel->startShell(QDir::homePath());
    m_bottomTabWidget->addTab(m_terminalPanel, "Interactive Bash Shell");

    mainVSplitter->addWidget(m_splitter);
    mainVSplitter->addWidget(m_bottomTabWidget);
    mainVSplitter->setStretchFactor(0, 1);
    mainVSplitter->setStretchFactor(1, 0);
    mainVSplitter->setSizes({600, 150});

    setCentralWidget(mainVSplitter);

    refreshFavoritesSidebar();
    refreshRecentsSidebar();

    // Connect tab change and close signals
    connect(m_leftTabWidget, &QTabWidget::currentChanged, this, &MainWindow::onLeftTabChanged);
    connect(m_rightTabWidget, &QTabWidget::currentChanged, this, &MainWindow::onRightTabChanged);
    connect(m_leftTabWidget, &QTabWidget::tabCloseRequested, this, &MainWindow::onTabCloseRequested);
    connect(m_rightTabWidget, &QTabWidget::tabCloseRequested, this, &MainWindow::onTabCloseRequested);

    m_leftTabWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    m_rightTabWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_leftTabWidget, &QTabWidget::customContextMenuRequested, this, &MainWindow::onTabContextMenuRequested);
    connect(m_rightTabWidget, &QTabWidget::customContextMenuRequested, this, &MainWindow::onTabContextMenuRequested);

    updateSiblingLinks();

    // Initialize system tray icon and menu
    m_trayIcon = new QSystemTrayIcon(this);
    m_trayIcon->setIcon(QIcon::fromTheme("audio-x-generic"));
    
    m_trayMenu = new QMenu(this);
    m_trayMenu->setStyleSheet("QMenu { background-color: #1e1e2e; color: #cdd6f4; border: 1px solid #313244; } QMenu::item:selected { background-color: #313244; color: #f5c2e7; }");
    
    QAction* actTrayTitle = m_trayMenu->addAction("Now Playing: None");
    actTrayTitle->setEnabled(false);
    m_trayMenu->addSeparator();
    
    QAction* actTrayPlay = m_trayMenu->addAction("Play / Pause");
    connect(actTrayPlay, &QAction::triggered, this, [this]() {
        if (m_previewPanel) m_previewPanel->onPlayPause();
    });
    
    QAction* actTrayStop = m_trayMenu->addAction("Stop");
    connect(actTrayStop, &QAction::triggered, this, [this]() {
        if (m_previewPanel) m_previewPanel->onStop();
    });
    
    QAction* actTrayNext = m_trayMenu->addAction("Next Track");
    connect(actTrayNext, &QAction::triggered, this, [this]() {
        if (m_previewPanel) m_previewPanel->onNextTrack();
    });
    
    QAction* actTrayPrev = m_trayMenu->addAction("Previous Track");
    connect(actTrayPrev, &QAction::triggered, this, [this]() {
        if (m_previewPanel) m_previewPanel->onPrevTrack();
    });
    
    m_trayMenu->addSeparator();
    QAction* actTrayShow = m_trayMenu->addAction("Show Amifiles");
    connect(actTrayShow, &QAction::triggered, this, [this]() {
        this->show();
        this->raise();
        this->activateWindow();
    });
    
    QAction* actTrayExit = m_trayMenu->addAction("Exit");
    connect(actTrayExit, &QAction::triggered, this, &QWidget::close);
    
    m_trayIcon->setContextMenu(m_trayMenu);
    m_trayIcon->setToolTip("Amifiles Media Player");
    
    connect(m_trayIcon, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            this->show();
            this->raise();
            this->activateWindow();
        }
    });
    
    m_trayIcon->show();

    // Wire player notifications to keep mini status bar controller synchronized
    connect(m_previewPanel->player(), &QMediaPlayer::sourceChanged, this, &MainWindow::updateMiniPlayer);
    connect(m_previewPanel->player(), &QMediaPlayer::durationChanged, this, &MainWindow::updateMiniPlayer);
    connect(m_previewPanel->player(), &QMediaPlayer::playbackStateChanged, this, &MainWindow::onMainPlayerStateChanged);
}

void MainWindow::setupActions() {
    QStyle* style = QApplication::style();

    // File Actions
    m_actNewFolder = new QAction(style->standardIcon(QStyle::SP_FileDialogNewFolder), "New Folder", this);
    m_actNewFolder->setShortcuts({ QKeySequence::New, QKeySequence(Qt::Key_F7) });
    m_actNewFolder->setToolTip("Create a new folder in active directory (F7)");
    connect(m_actNewFolder, &QAction::triggered, this, &MainWindow::onNewFolderAction);

    m_actProperties = new QAction(style->standardIcon(QStyle::SP_MessageBoxInformation), "Properties", this);
    m_actProperties->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Return));
    m_actProperties->setToolTip("Show properties for selected item");
    connect(m_actProperties, &QAction::triggered, this, &MainWindow::onShowPropertiesAction);

    // Edit Actions
    m_actCut = new QAction(style->standardIcon(QStyle::SP_DialogDiscardButton), "Cut", this);
    m_actCut->setShortcut(QKeySequence::Cut);
    m_actCut->setToolTip("Cut selected items to clipboard");
    connect(m_actCut, &QAction::triggered, this, &MainWindow::onCutAction);

    m_actCopy = new QAction(style->standardIcon(QStyle::SP_DialogSaveButton), "Copy", this);
    m_actCopy->setShortcut(QKeySequence::Copy);
    m_actCopy->setToolTip("Copy selected items to clipboard");
    connect(m_actCopy, &QAction::triggered, this, &MainWindow::onCopyAction);

    m_actPaste = new QAction(style->standardIcon(QStyle::SP_DialogOpenButton), "Paste", this);
    m_actPaste->setShortcut(QKeySequence::Paste);
    m_actPaste->setToolTip("Paste items from clipboard");
    connect(m_actPaste, &QAction::triggered, this, &MainWindow::onPasteAction);

    m_actDelete = new QAction(style->standardIcon(QStyle::SP_TrashIcon), "Delete", this);
    m_actDelete->setShortcuts({ QKeySequence::Delete, QKeySequence(Qt::Key_F8) });
    m_actDelete->setToolTip("Permanently delete selected items (F8)");
    connect(m_actDelete, &QAction::triggered, this, &MainWindow::onDeleteAction);

    m_actRename = new QAction(style->standardIcon(QStyle::SP_FileDialogInfoView), "Rename", this);
    m_actRename->setShortcut(QKeySequence(Qt::Key_F2));
    m_actRename->setToolTip("Rename selected item");
    connect(m_actRename, &QAction::triggered, this, &MainWindow::onRenameAction);

    m_actEdit = new QAction(style->standardIcon(QStyle::SP_FileIcon), "Edit Selected File", this);
    m_actEdit->setShortcut(QKeySequence(Qt::Key_F4));
    m_actEdit->setToolTip("Edit selected file in inline/built-in editor (F4)");
    connect(m_actEdit, &QAction::triggered, this, &MainWindow::onEditAction);

    m_actRefresh = new QAction(style->standardIcon(QStyle::SP_BrowserReload), "Refresh", this);
    m_actRefresh->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    m_actRefresh->setToolTip("Refresh current directory listing");
    connect(m_actRefresh, &QAction::triggered, this, &MainWindow::onRefreshAction);

    m_actBulkRename = new QAction(style->standardIcon(QStyle::SP_DialogResetButton), "Bulk Rename...", this);
    m_actBulkRename->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R));
    m_actBulkRename->setToolTip("Open the bulk rename tool for selected files");
    connect(m_actBulkRename, &QAction::triggered, this, &MainWindow::onBulkRenameAction);

    m_actCopyToSibling = new QAction(style->standardIcon(QStyle::SP_DialogSaveButton), "Copy to Sibling", this);
    m_actCopyToSibling->setShortcut(QKeySequence(Qt::Key_F5));
    m_actCopyToSibling->setToolTip("Copy selected items to the opposite panel (F5)");
    connect(m_actCopyToSibling, &QAction::triggered, this, &MainWindow::onCopyToSiblingAction);

    m_actMoveToSibling = new QAction(style->standardIcon(QStyle::SP_DialogDiscardButton), "Move to Sibling", this);
    m_actMoveToSibling->setShortcut(QKeySequence(Qt::Key_F6));
    m_actMoveToSibling->setToolTip("Move selected items to the opposite panel (F6)");
    connect(m_actMoveToSibling, &QAction::triggered, this, &MainWindow::onMoveToSiblingAction);

    m_actClonePathToSibling = new QAction(style->standardIcon(QStyle::SP_FileDialogContentsView), "Clone Path to Sibling", this);
    m_actClonePathToSibling->setShortcut(QKeySequence(Qt::Key_F9));
    m_actClonePathToSibling->setToolTip("Navigate the opposite panel to the active panel's directory (F9)");
    connect(m_actClonePathToSibling, &QAction::triggered, this, [this]() {
        if (m_activePanel) {
            onClonePathRequested(m_activePanel->currentPath());
        }
    });

    m_actCompareSync = new QAction(style->standardIcon(QStyle::SP_DialogYesButton), "Compare & Sync Folders...", this);
    m_actCompareSync->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));
    m_actCompareSync->setToolTip("Compare left and right folder contents and synchronize them");
    m_actCompareSync->setStatusTip("Compare left and right folder contents and synchronize them");
    connect(m_actCompareSync, &QAction::triggered, this, &MainWindow::onCompareSyncAction);

    m_actDuplicateFinder = new QAction(style->standardIcon(QStyle::SP_MessageBoxQuestion), "Find Duplicate Files...", this);
    m_actDuplicateFinder->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_U));
    m_actDuplicateFinder->setToolTip("Find duplicate files by size or hash in directories");
    m_actDuplicateFinder->setStatusTip("Find duplicate files by size or hash in directories");
    connect(m_actDuplicateFinder, &QAction::triggered, this, &MainWindow::onDuplicateFinderAction);

    // Layout Toggle Actions
    m_actToggleDualPane = new QAction("Dual Pane View", this);
    m_actToggleDualPane->setCheckable(true);
    m_actToggleDualPane->setChecked(true);
    m_actToggleDualPane->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));
    m_actToggleDualPane->setToolTip("Toggle between single and dual pane file display");
    m_actToggleDualPane->setStatusTip("Toggle between single and dual pane file display");
    connect(m_actToggleDualPane, &QAction::toggled, this, &MainWindow::onToggleDualPane);

    m_actTogglePreview = new QAction("Preview Pane", this);
    m_actTogglePreview->setCheckable(true);
    m_actTogglePreview->setChecked(true);
    m_actTogglePreview->setShortcuts({ QKeySequence(Qt::CTRL | Qt::Key_P), QKeySequence(Qt::Key_F3) });
    m_actTogglePreview->setToolTip("Toggle the file preview panel on/off (F3 / Ctrl+P)");
    m_actTogglePreview->setStatusTip("Toggle the file preview panel on/off (F3 / Ctrl+P)");
    connect(m_actTogglePreview, &QAction::toggled, this, &MainWindow::onTogglePreview);

    m_actToggleInspector = new QAction("🔍 Inspector & POSIX Permissions", this);
    m_actToggleInspector->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_I));
    m_actToggleInspector->setToolTip("Toggle file inspector & POSIX permissions (Ctrl+I)");
    m_actToggleInspector->setStatusTip("Toggle file inspector & POSIX permissions (Ctrl+I)");
    connect(m_actToggleInspector, &QAction::triggered, this, [this]() {
        executeInternalCommand("ToggleInspector");
    });

    m_actCommandPalette = new QAction("Command Palette...", this);
    m_actCommandPalette->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P));
    m_actCommandPalette->setToolTip("Open spotlight command palette dialog");
    m_actCommandPalette->setStatusTip("Open spotlight command palette dialog");
    connect(m_actCommandPalette, &QAction::triggered, this, &MainWindow::onCommandPaletteAction);

    m_actScreenGrab = new QAction("Screen Grab Tool...", this);
    m_actScreenGrab->setShortcut(QKeySequence("Ctrl+Shift+G"));
    m_actScreenGrab->setToolTip("Capture full screen, active window, or customized region snippet (Ctrl+Shift+G)");
    m_actScreenGrab->setStatusTip("Capture full screen, active window, or customized region snippet (Ctrl+Shift+G)");
    connect(m_actScreenGrab, &QAction::triggered, this, &MainWindow::onScreenGrabAction);

    m_actAdvancedTagEditor = new QAction("Advanced Music Tag Editor...", this);
    m_actAdvancedTagEditor->setShortcut(QKeySequence("Ctrl+Alt+T"));
    m_actAdvancedTagEditor->setToolTip("Open advanced built-in music metadata editor and bulk tagger");
    m_actAdvancedTagEditor->setStatusTip("Open advanced built-in music metadata editor and bulk tagger");
    connect(m_actAdvancedTagEditor, &QAction::triggered, this, &MainWindow::onAdvancedTagEditorAction);

    m_actMutePreview = new QAction("Mute Preview Audio", this);
    m_actMutePreview->setCheckable(true);
    m_actMutePreview->setChecked(false);
    m_actMutePreview->setToolTip("Mute the file preview panel audio output");
    connect(m_actMutePreview, &QAction::toggled, this, &MainWindow::onMutePreview);

    // Age Coloring Highlights Toggle Action
    m_actToggleAgeColoring = new QAction("Enable File Age Overlay", this);
    m_actToggleAgeColoring->setCheckable(true);
    m_actToggleAgeColoring->setChecked(true);
    m_actToggleAgeColoring->setToolTip("Highlight files by customized age color & emoji rules");
    connect(m_actToggleAgeColoring, &QAction::toggled, this, &MainWindow::onToggleAgeColoring);

    m_actConfigureAgeStyling = new QAction("Configure File Age Styles...", this);
    m_actConfigureAgeStyling->setToolTip("Set custom time thresholds, text colors, and emoji badges for file age");
    connect(m_actConfigureAgeStyling, &QAction::triggered, this, &MainWindow::onConfigureAgeStyling);

    m_actToggleArchiveNav = new QAction("Enable Archive Navigation", this);
    m_actToggleArchiveNav->setCheckable(true);
    m_actToggleArchiveNav->setChecked(true);
    m_actToggleArchiveNav->setToolTip("Allows browsing archives (.zip, .tar.gz, etc.) like directories");
    connect(m_actToggleArchiveNav, &QAction::toggled, this, &MainWindow::onToggleArchiveNav);

    m_actToggleArchiveWrite = new QAction("Allow Modifications to Archives / Disk Images", this);
    m_actToggleArchiveWrite->setCheckable(true);
    m_actToggleArchiveWrite->setChecked(false);
    m_actToggleArchiveWrite->setToolTip("Allows drag-and-drop file additions and deletions inside archives and disk images");
    connect(m_actToggleArchiveWrite, &QAction::toggled, this, &MainWindow::onToggleArchiveWrite);

    m_actToggleHorizontalSplit = new QAction("Split Panels Horizontally (Top/Bottom)", this);
    m_actToggleHorizontalSplit->setCheckable(true);
    m_actToggleHorizontalSplit->setChecked(false);
    m_actToggleHorizontalSplit->setToolTip("Stacks file panels vertically: Right panel on Top, Left panel on Bottom");
    connect(m_actToggleHorizontalSplit, &QAction::toggled, this, &MainWindow::onToggleHorizontalSplit);

    m_actToggleCasingOverlays = new QAction("Enable Media Casing Overlays", this);
    m_actToggleCasingOverlays->setCheckable(true);
    m_actToggleCasingOverlays->setChecked(true);
    m_actToggleCasingOverlays->setToolTip("Renders DVD/CD case overlays over folders containing cover art");
    connect(m_actToggleCasingOverlays, &QAction::toggled, this, &MainWindow::onToggleCasingOverlays);

    // Toggle Drives Menu Action
    m_actToggleDrivesMenu = new QAction("Attached Drives Menu", this);
    m_actToggleDrivesMenu->setCheckable(true);
    m_actToggleDrivesMenu->setChecked(true);
    m_actToggleDrivesMenu->setToolTip("Show/hide the Drives menu in the menu bar");
    connect(m_actToggleDrivesMenu, &QAction::toggled, this, &MainWindow::onToggleDrivesMenu);

    // Toggle Drives Toolbar Action
    m_actToggleDrivesToolbar = new QAction("Drives Toolbar", this);
    m_actToggleDrivesToolbar->setCheckable(true);
    m_actToggleDrivesToolbar->setChecked(true);
    m_actToggleDrivesToolbar->setToolTip("Show/hide the attached drives toolbar");
    connect(m_actToggleDrivesToolbar, &QAction::toggled, this, &MainWindow::onToggleDrivesToolbar);

    m_actToggleCenterOps = new QAction("Central Operations Button Bar", this);
    m_actToggleCenterOps->setCheckable(true);
    m_actToggleCenterOps->setChecked(true);
    m_actToggleCenterOps->setToolTip("Show/hide a vertical file operations buttons bar situated between the left and right panels");
    connect(m_actToggleCenterOps, &QAction::toggled, this, &MainWindow::onToggleCenterOps);

    m_actToggleSyncScroll = new QAction("Synchronize Scrolling", this);
    m_actToggleSyncScroll->setCheckable(true);
    m_actToggleSyncScroll->setChecked(false);
    m_actToggleSyncScroll->setToolTip("Scroll left and right folder panels in parallel (Ctrl+Shift+S)");
    m_actToggleSyncScroll->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    connect(m_actToggleSyncScroll, &QAction::toggled, this, &MainWindow::onToggleSyncScroll);

    // Toggle Favorites Sidebar Action
    m_actToggleFavoritesSidebar = new QAction("Favorites Sidebar", this);
    m_actToggleFavoritesSidebar->setCheckable(true);
    m_actToggleFavoritesSidebar->setChecked(true);
    m_actToggleFavoritesSidebar->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F));
    m_actToggleFavoritesSidebar->setToolTip("Show/hide the Favorites sidebar");
    connect(m_actToggleFavoritesSidebar, &QAction::toggled, this, &MainWindow::onToggleFavoritesSidebar);

    // Toggle Console Action
    m_actToggleConsole = new QAction("Command Output Console", this);
    m_actToggleConsole->setCheckable(true);
    m_actToggleConsole->setChecked(true);
    m_actToggleConsole->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    m_actToggleConsole->setToolTip("Toggle command script output console window");
    connect(m_actToggleConsole, &QAction::toggled, this, &MainWindow::onToggleConsole);

    m_actShowAudioCoverArt = new QAction("Show Audio Cover Art in Preview", this);
    m_actShowAudioCoverArt->setCheckable(true);
    m_actShowAudioCoverArt->setChecked(true);
    m_actShowAudioCoverArt->setToolTip("Toggle displaying audio album art background inside the preview panel");
    connect(m_actShowAudioCoverArt, &QAction::toggled, this, &MainWindow::onToggleAudioCoverArt);

    m_actToggleSpectrum = new QAction("Show Spectrum Visualizer in Preview", this);
    m_actToggleSpectrum->setCheckable(true);
    m_actToggleSpectrum->setChecked(true);
    m_actToggleSpectrum->setToolTip("Toggle displaying the bouncy retro spectrum visualizer on music playback");
    connect(m_actToggleSpectrum, &QAction::toggled, this, &MainWindow::onToggleSpectrum);

    m_actAutoSaveLayout = new QAction("Auto-save Layout on Close", this);
    m_actAutoSaveLayout->setCheckable(true);
    m_actAutoSaveLayout->setChecked(false);
    m_actAutoSaveLayout->setToolTip("Automatically persist toolbar positions and window dimensions when closing");
    connect(m_actAutoSaveLayout, &QAction::toggled, this, [](bool checked) {
        QSettings settings("Amifiles", "Amifiles");
        settings.setValue("layout/auto_save", checked);
    });

    m_actPreferences = new QAction("Preferences...", this);
    m_actPreferences->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Comma));
    m_actPreferences->setToolTip("Open unified preferences control center dialog");
    m_actPreferences->setStatusTip("Open unified preferences control center dialog");
    connect(m_actPreferences, &QAction::triggered, this, &MainWindow::onPreferencesAction);

    m_actMediaPreferences = new QAction("Media Player Preferences...", this);
    m_actMediaPreferences->setToolTip("Open preferences on the Media Player tab");
    m_actMediaPreferences->setStatusTip("Open preferences on the Media Player tab");
    connect(m_actMediaPreferences, &QAction::triggered, this, &MainWindow::onMediaPreferences);

    m_actBypassFolderProfiles = new QAction("Bypass Folder Profiles", this);
    m_actBypassFolderProfiles->setCheckable(true);
    m_actBypassFolderProfiles->setToolTip("Temporarily ignore all folder profiles/rules for debugging layout issues");
    m_actBypassFolderProfiles->setStatusTip("Temporarily ignore all folder profiles/rules for debugging layout issues");
    connect(m_actBypassFolderProfiles, &QAction::triggered, this, [this](bool checked) {
        QSettings settings("Amifiles", "Amifiles");
        settings.setValue("preferences/bypass_folder_rules", checked);
        m_hasActiveFolderRule = false;
        if (m_activePanel) {
            applyFolderRules(m_activePanel->currentPath());
        }
    });

    m_actThemeStudio = new QAction("Catppuccin Theme Studio...", this);
    m_actThemeStudio->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T));
    m_actThemeStudio->setToolTip("Open Catppuccin theme customizer (Ctrl+Shift+T)");
    m_actThemeStudio->setStatusTip("Open Catppuccin theme customizer (Ctrl+Shift+T)");
    connect(m_actThemeStudio, &QAction::triggered, this, &MainWindow::onThemeStudioAction);

    m_actConfigureCustomMenus = new QAction(style->standardIcon(QStyle::SP_CustomBase), "Configure Custom Menus...", this);
    m_actConfigureCustomMenus->setToolTip("Create custom top-level menus, submenus, separators, and app launchers");
    m_actConfigureCustomMenus->setStatusTip("Create custom top-level menus, submenus, separators, and app launchers");
    connect(m_actConfigureCustomMenus, &QAction::triggered, this, &MainWindow::onConfigureCustomMenus);

    m_actConfigureContextMenu = new QAction(style->standardIcon(QStyle::SP_CustomBase), "Configure Context Menu...", this);
    m_actConfigureContextMenu->setToolTip("Fully customize the right-click file context menus");
    m_actConfigureContextMenu->setStatusTip("Fully customize the right-click file context menus");
    connect(m_actConfigureContextMenu, &QAction::triggered, this, &MainWindow::onConfigureContextMenu);

    m_actConfigureToolbars = new QAction(style->standardIcon(QStyle::SP_CustomBase), "Configure Toolbars...", this);
    m_actConfigureToolbars->setToolTip("Add, remove, or customize multiple floating/dockable toolbars");
    m_actConfigureToolbars->setStatusTip("Add, remove, or customize multiple floating/dockable toolbars");
    connect(m_actConfigureToolbars, &QAction::triggered, this, &MainWindow::onConfigureToolbars);



    m_actSaveLayoutNow = new QAction("Save Current Layout Now", this);
    m_actSaveLayoutNow->setToolTip("Manually save toolbar positions and window dimensions");
    connect(m_actSaveLayoutNow, &QAction::triggered, this, &MainWindow::onSaveLayoutNow);

    m_actResetLayout = new QAction("Reset Layout to Defaults", this);
    m_actResetLayout->setToolTip("Restore all toolbars and panels to their factory positions");
    connect(m_actResetLayout, &QAction::triggered, this, &MainWindow::onResetLayout);

    m_actBackupSettings = new QAction("Save Settings to Backup File...", this);
    m_actBackupSettings->setToolTip("Export all settings and layouts to a backup file");
    connect(m_actBackupSettings, &QAction::triggered, this, &MainWindow::onBackupSettings);

    m_actRestoreSettings = new QAction("Load Settings from Backup File...", this);
    m_actRestoreSettings->setToolTip("Import settings and layouts from a backup file");
    connect(m_actRestoreSettings, &QAction::triggered, this, &MainWindow::onRestoreSettings);

    m_actConfigureFolderLayouts = new QAction("Folder Profiles & Layouts...", this);
    m_actConfigureFolderLayouts->setToolTip("Create, manage, or restore UI layout and theme profiles for specific folders");
    m_actConfigureFolderLayouts->setStatusTip("Create, manage, or restore UI layout and theme profiles for specific folders");
    connect(m_actConfigureFolderLayouts, &QAction::triggered, this, &MainWindow::onConfigureFolderLayouts);

    m_actSaveFolderProfileForCurrentDir = new QAction("Save Current Layout as Folder Profile...", this);
    m_actSaveFolderProfileForCurrentDir->setToolTip("Save the current panel view mode, toolbars, and menus configuration as a profile for this folder path");
    m_actSaveFolderProfileForCurrentDir->setStatusTip("Save the current panel view mode, toolbars, and menus configuration as a profile for this folder path");
    connect(m_actSaveFolderProfileForCurrentDir, &QAction::triggered, this, &MainWindow::onSaveFolderProfileForCurrentDir);

    m_actSaveDefaultProfile = new QAction("Save Current Layout as Default Profile", this);
    m_actSaveDefaultProfile->setToolTip("Save the current layout settings (views, toolbars, sidebars) as the global Default Profile");
    m_actSaveDefaultProfile->setStatusTip("Save the current layout settings (views, toolbars, sidebars) as the global Default Profile");
    connect(m_actSaveDefaultProfile, &QAction::triggered, this, &MainWindow::onSaveDefaultProfile);

    m_actLoadDefaultProfile = new QAction("Load Default Profile", this);
    m_actLoadDefaultProfile->setToolTip("Reset the layout configuration to the global Default Profile");
    m_actLoadDefaultProfile->setStatusTip("Reset the layout configuration to the global Default Profile");
    connect(m_actLoadDefaultProfile, &QAction::triggered, this, &MainWindow::onLoadDefaultProfile);

    m_actAutoSizeColumns = new QAction("Auto-Size All Columns", this);
    m_actAutoSizeColumns->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A));
    m_actAutoSizeColumns->setToolTip("Auto-fit all column widths to their contents (Ctrl+Shift+A)");
    m_actAutoSizeColumns->setStatusTip("Auto-fit all column widths to their contents (Ctrl+Shift+A)");
    connect(m_actAutoSizeColumns, &QAction::triggered, this, &MainWindow::onAutoSizeColumns);

    m_actToggleZenMode = new QAction("Toggle Clean Zen Interface", this);
    m_actToggleZenMode->setShortcut(QKeySequence(Qt::Key_F11));
    m_actToggleZenMode->setToolTip("Toggle distraction-free Zen Mode (F11)");
    m_actToggleZenMode->setStatusTip("Toggle distraction-free Zen Mode (F11)");
    this->addAction(m_actToggleZenMode);
    connect(m_actToggleZenMode, &QAction::triggered, this, [this]() {
        setZenMode(!m_zenMode);
    });

    m_actToggleToolbarEditMode = new QAction("Unlock Toolbar Layout Edit Mode", this);
    m_actToggleToolbarEditMode->setCheckable(true);
    {
        QSettings s("Amifiles", "Amifiles");
        bool em = s.value("preferences/toolbar_edit_mode", false).toBool();
        m_actToggleToolbarEditMode->setChecked(em);
        m_actToggleToolbarEditMode->setText(em ? "Lock Toolbar Layout" : "Unlock Toolbar Layout Edit Mode");
    }
    m_actToggleToolbarEditMode->setToolTip("Toggle dynamic layout editing (drag-and-drop reorganization, custom icons/labels)");
    connect(m_actToggleToolbarEditMode, &QAction::triggered, this, [this](bool checked) {
        QSettings s("Amifiles", "Amifiles");
        s.setValue("preferences/toolbar_edit_mode", checked);
        m_actToggleToolbarEditMode->setText(checked ? "Lock Toolbar Layout" : "Unlock Toolbar Layout Edit Mode");
        rebuildToolBars();
    });

    m_actConfigureBackupSchedule = new QAction("Configure Backup Schedule...", this);
    m_actConfigureBackupSchedule->setToolTip("Define automated copy and sync backup schedules for directories");
    m_actConfigureBackupSchedule->setStatusTip("Define automated copy and sync backup schedules for directories");
    connect(m_actConfigureBackupSchedule, &QAction::triggered, this, &MainWindow::onConfigureBackupSchedule);

    m_actCreateSmartCollection = new QAction("Create Smart Collection...", this);
    m_actCreateSmartCollection->setToolTip("Create dynamic folder collections based on custom search criteria");
    m_actCreateSmartCollection->setStatusTip("Create dynamic folder collections based on custom search criteria");
    connect(m_actCreateSmartCollection, &QAction::triggered, this, &MainWindow::onCreateSmartCollectionAction);

    m_actConfigureAutoTags = new QAction("Configure Auto-Tagging Rules...", this);
    m_actConfigureAutoTags->setToolTip("Define dynamic rules to automatically assign tags and colors to files");
    m_actConfigureAutoTags->setStatusTip("Define dynamic rules to automatically assign tags and colors to files");
    connect(m_actConfigureAutoTags, &QAction::triggered, this, &MainWindow::onConfigureAutoTags);

    m_actConfigureAutoOrganizer = new QAction("Configure Smart Auto-Organizer...", this);
    m_actConfigureAutoOrganizer->setToolTip("Define background rules to automatically sort files into subfolders");
    m_actConfigureAutoOrganizer->setStatusTip("Define background rules to automatically sort files into subfolders");
    connect(m_actConfigureAutoOrganizer, &QAction::triggered, this, &MainWindow::onConfigureAutoOrganizer);

    m_actRemoteMountsManager = new QAction("Remote Mounts Manager...", this);
    m_actRemoteMountsManager->setToolTip("Configure, mount, or unmount remote FTP, SFTP, Samba, and Cloud folders");
    m_actRemoteMountsManager->setStatusTip("Configure, mount, or unmount remote FTP, SFTP, Samba, and Cloud folders");
    connect(m_actRemoteMountsManager, &QAction::triggered, this, &MainWindow::onRemoteMountsManager);

    // Toggle Flat View Action
    m_actToggleFlatView = new QAction("Flat View (Recursion Mode)", this);
    m_actToggleFlatView->setCheckable(true);
    m_actToggleFlatView->setChecked(false);
    m_actToggleFlatView->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_F));
    m_actToggleFlatView->setToolTip("Toggle flat list representation recursively showing subdirectories");
    connect(m_actToggleFlatView, &QAction::toggled, this, &MainWindow::onToggleFlatView);

    // Show Hidden Files Action
    m_actShowHiddenFiles = new QAction("Show Hidden Files & Folders", this);
    m_actShowHiddenFiles->setCheckable(true);
    m_actShowHiddenFiles->setChecked(false);
    m_actShowHiddenFiles->setShortcut(QKeySequence("Ctrl+H"));
    m_actShowHiddenFiles->setToolTip("Toggle showing hidden files and folders");
    connect(m_actShowHiddenFiles, &QAction::toggled, this, &MainWindow::onToggleShowHiddenFiles);

    // Individual panel filter toggle actions
    m_actLeftShowFilterText = new QAction("Left Panel Text Filter Bar", this);
    m_actLeftShowFilterText->setCheckable(true);
    m_actLeftShowFilterText->setChecked(true);
    connect(m_actLeftShowFilterText, &QAction::toggled, this, &MainWindow::onToggleLeftFilterText);

    m_actLeftShowCategoryButtons = new QAction("Left Panel Category Buttons", this);
    m_actLeftShowCategoryButtons->setCheckable(true);
    m_actLeftShowCategoryButtons->setChecked(true);
    connect(m_actLeftShowCategoryButtons, &QAction::toggled, this, &MainWindow::onToggleLeftCategoryButtons);

    m_actRightShowFilterText = new QAction("Right Panel Text Filter Bar", this);
    m_actRightShowFilterText->setCheckable(true);
    m_actRightShowFilterText->setChecked(true);
    connect(m_actRightShowFilterText, &QAction::toggled, this, &MainWindow::onToggleRightFilterText);

    m_actRightShowCategoryButtons = new QAction("Right Panel Category Buttons", this);
    m_actRightShowCategoryButtons->setCheckable(true);
    m_actRightShowCategoryButtons->setChecked(true);
    connect(m_actRightShowCategoryButtons, &QAction::toggled, this, &MainWindow::onToggleRightCategoryButtons);
    m_actNewTab = new QAction("New Tab", this);
    m_actNewTab->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_T));
    m_actNewTab->setToolTip("Open a new folder tab (Ctrl+T)");
    connect(m_actNewTab, &QAction::triggered, this, &MainWindow::onNewTabAction);

    m_actCloseTab = new QAction("Close Tab", this);
    m_actCloseTab->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    m_actCloseTab->setToolTip("Close the current tab (Ctrl+W)");
    connect(m_actCloseTab, &QAction::triggered, this, &MainWindow::onCloseTabAction);

    m_actShowHelp = new QAction(style->standardIcon(QStyle::SP_DialogHelpButton), "User Guide & Documentation", this);
    m_actShowHelp->setShortcut(QKeySequence(Qt::Key_F1));
    m_actShowHelp->setToolTip("Open user manual (F1)");
    connect(m_actShowHelp, &QAction::triggered, this, &MainWindow::onShowHelpAction);

    m_actSpaceAnalyzer = new QAction(style->standardIcon(QStyle::SP_DriveHDIcon), "Folder Space Analyzer...", this);
    m_actSpaceAnalyzer->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    m_actSpaceAnalyzer->setToolTip("View visual directory size analysis (Ctrl+L)");
    connect(m_actSpaceAnalyzer, &QAction::triggered, this, &MainWindow::onSpaceAnalyzerAction);

    m_actSmartHome = new QAction(style->standardIcon(QStyle::SP_ComputerIcon), "Smart Home", this);
    m_actSmartHome->setToolTip("Navigate active tab to Smart Home Dashboard");
    connect(m_actSmartHome, &QAction::triggered, this, [this]() {
        if (m_activePanel) m_activePanel->setPath("smart://home");
    });
    addAction(m_actSmartHome);

    m_actHome = new QAction(style->standardIcon(QStyle::SP_DirHomeIcon), "Home Directory", this);
    m_actHome->setToolTip("Navigate active tab to User Home Directory (/home/dave)");
    connect(m_actHome, &QAction::triggered, this, [this]() {
        if (m_activePanel) m_activePanel->setPath(QDir::homePath());
    });
    addAction(m_actHome);

    // Bind actions to window to ensure keyboard shortcuts work globally
    addAction(m_actNewFolder);
    addAction(m_actProperties);
    addAction(m_actCut);
    addAction(m_actCopy);
    addAction(m_actPaste);
    addAction(m_actDelete);
    addAction(m_actRename);
    addAction(m_actRefresh);
    addAction(m_actBulkRename);
    addAction(m_actToggleDualPane);
    addAction(m_actTogglePreview);
    addAction(m_actToggleAgeColoring);
    addAction(m_actToggleDrivesMenu);
    addAction(m_actToggleDrivesToolbar);
    addAction(m_actToggleFavoritesSidebar);
    addAction(m_actLeftShowFilterText);
    addAction(m_actLeftShowCategoryButtons);
    addAction(m_actRightShowFilterText);
    addAction(m_actRightShowCategoryButtons);
    addAction(m_actToggleConsole);
    addAction(m_actToggleFlatView);
    addAction(m_actShowHiddenFiles);
    addAction(m_actCompareSync);
    addAction(m_actDuplicateFinder);
    addAction(m_actNewTab);
    addAction(m_actCloseTab);
    addAction(m_actShowHelp);
    addAction(m_actSpaceAnalyzer);

    m_actKeybindings = new QAction("Keyboard Shortcuts...", this);
    m_actKeybindings->setToolTip("Configure custom keyboard shortcuts");
    m_actKeybindings->setStatusTip("Configure custom keyboard shortcuts");
    connect(m_actKeybindings, &QAction::triggered, this, &MainWindow::onKeybindingsEditorAction);
    addAction(m_actKeybindings);

    m_actCalculateChecksum = new QAction("Calculate Checksum Hash...", this);
    m_actCalculateChecksum->setToolTip("Calculate MD5/SHA-1/SHA-256 hash for a file");
    m_actCalculateChecksum->setStatusTip("Calculate MD5/SHA-1/SHA-256 hash for a file");
    connect(m_actCalculateChecksum, &QAction::triggered, this, &MainWindow::onCalculateChecksum);
    addAction(m_actCalculateChecksum);

    m_actAdvancedSearch = new QAction("Advanced Search & Filtering...", this);
    m_actAdvancedSearch->setToolTip("Asynchronously search files with wildcards, regex, size, and date filters");
    m_actAdvancedSearch->setStatusTip("Asynchronously search files with wildcards, regex, size, and date filters");
    m_actAdvancedSearch->setShortcut(QKeySequence("Ctrl+Shift+F"));
    connect(m_actAdvancedSearch, &QAction::triggered, this, &MainWindow::onAdvancedSearch);
    addAction(m_actAdvancedSearch);

    m_actSecureShred = new QAction("Secure Shred files...", this);
    m_actSecureShred->setToolTip("Securely shred and delete files permanently");
    m_actSecureShred->setStatusTip("Securely shred and delete files permanently");
    connect(m_actSecureShred, &QAction::triggered, this, &MainWindow::onSecureShred);
    addAction(m_actSecureShred);

    m_actRemoteMount = new QAction("Mount Remote Share...", this);
    m_actRemoteMount->setToolTip("Mount SFTP/FTP/Samba directory locally");
    m_actRemoteMount->setStatusTip("Mount SFTP/FTP/Samba directory locally");
    connect(m_actRemoteMount, &QAction::triggered, this, &MainWindow::onRemoteMount);
    addAction(m_actRemoteMount);

    m_actCloudMount = new QAction("Rclone Cloud Mounts...", this);
    m_actCloudMount->setToolTip("Configure and mount Google Drive, OneDrive, or Dropbox");
    m_actCloudMount->setStatusTip("Configure and mount Google Drive, OneDrive, or Dropbox");
    connect(m_actCloudMount, &QAction::triggered, this, &MainWindow::onCloudMount);
    addAction(m_actCloudMount);

    m_actCreateVhd = new QAction("Create Virtual Hard Disk (VHD)...", this);
    m_actCreateVhd->setToolTip("Create a new fixed VHD virtual disk (compatible with MiSTer FPGA, VMs, etc.)");
    m_actCreateVhd->setStatusTip("Create a new fixed VHD virtual disk (compatible with MiSTer FPGA, VMs, etc.)");
    connect(m_actCreateVhd, &QAction::triggered, this, &MainWindow::onCreateVhd);
    addAction(m_actCreateVhd);

    m_actImageConvert = new QAction("Batch Image Converter...", this);
    m_actImageConvert->setToolTip("Bulk format conversion and resizing for images");
    m_actImageConvert->setStatusTip("Bulk format conversion and resizing for images");
    connect(m_actImageConvert, &QAction::triggered, this, &MainWindow::onImageConvert);
    addAction(m_actImageConvert);

    m_actFolderImageRenamer = new QAction("Recursive Folder Image Renamer...", this);
    m_actFolderImageRenamer->setToolTip("Recursively find and rename images (e.g., folder.jpg to poster.png) across all subfolders");
    m_actFolderImageRenamer->setStatusTip("Recursively find and rename images (e.g., folder.jpg to poster.png) across all subfolders");
    connect(m_actFolderImageRenamer, &QAction::triggered, this, &MainWindow::onFolderImageRenamer);
    addAction(m_actFolderImageRenamer);

    m_actProcessManager = new QAction("System Monitor...", this);
    m_actProcessManager->setToolTip("Monitor CPU/Memory and manage running processes");
    m_actProcessManager->setStatusTip("Monitor CPU/Memory and manage running processes");
    connect(m_actProcessManager, &QAction::triggered, this, &MainWindow::onProcessManagerAction);
    addAction(m_actProcessManager);

    m_actEncryptVault = new QAction("Encrypt into Vault...", this);
    m_actEncryptVault->setToolTip("Secure password-lock directories/files using AES-256");
    m_actEncryptVault->setStatusTip("Secure password-lock directories/files using AES-256");
    connect(m_actEncryptVault, &QAction::triggered, this, &MainWindow::onEncryptVault);
    addAction(m_actEncryptVault);

    m_actDecryptVault = new QAction("Decrypt Vault...", this);
    m_actDecryptVault->setToolTip("Unlock password-protected secure vaults");
    m_actDecryptVault->setStatusTip("Unlock password-protected secure vaults");
    connect(m_actDecryptVault, &QAction::triggered, this, &MainWindow::onDecryptVault);
    addAction(m_actDecryptVault);

    m_actPlayFolder = new QAction("Play Entire Folder", this);
    m_actPlayFolder->setToolTip("Play all media files in the current or selected folder");
    m_actPlayFolder->setStatusTip("Play all media files in the current or selected folder");
    connect(m_actPlayFolder, &QAction::triggered, this, [this]() {
        if (m_activePanel) m_activePanel->playCurrentOrSelectedFolder();
    });
    addAction(m_actPlayFolder);

    m_actQueueFolder = new QAction("Queue Folder to Playlist", this);
    m_actQueueFolder->setToolTip("Queue all media files in the current or selected folder to playlist");
    m_actQueueFolder->setStatusTip("Queue all media files in the current or selected folder to playlist");
    connect(m_actQueueFolder, &QAction::triggered, this, [this]() {
        if (m_activePanel) m_activePanel->queueCurrentOrSelectedFolder();
    });
    addAction(m_actQueueFolder);

    m_actPlayQueue = new QAction("Play Playlist Queue", this);
    m_actPlayQueue->setToolTip("Play the current playlist queue in fullscreen");
    m_actPlayQueue->setStatusTip("Play the current playlist queue in fullscreen");
    connect(m_actPlayQueue, &QAction::triggered, this, [this]() {
        if (m_activePanel) m_activePanel->playPlaylistQueue();
    });
    addAction(m_actPlayQueue);

    m_actPlayCollection = new QAction("Play Collection", this);
    m_actPlayCollection->setToolTip("Play the current album/season/collection recursively");
    m_actPlayCollection->setStatusTip("Play the current album/season/collection recursively");
    connect(m_actPlayCollection, &QAction::triggered, this, [this]() {
        if (m_activePanel) m_activePanel->playCollection();
    });
    addAction(m_actPlayCollection);

    // Register action mapping for custom keybindings
    registerKeybindableAction("copy", m_actCopy);
    registerKeybindableAction("cut", m_actCut);
    registerKeybindableAction("paste", m_actPaste);
    registerKeybindableAction("delete", m_actDelete);
    registerKeybindableAction("rename", m_actRename);
    registerKeybindableAction("new_folder", m_actNewFolder);
    registerKeybindableAction("properties", m_actProperties);
    registerKeybindableAction("refresh", m_actRefresh);
    registerKeybindableAction("toggle_dual_pane", m_actToggleDualPane);
    registerKeybindableAction("toggle_preview", m_actTogglePreview);
    registerKeybindableAction("mute_preview", m_actMutePreview);
    registerKeybindableAction("toggle_flat_view", m_actToggleFlatView);
    registerKeybindableAction("compare_sync", m_actCompareSync);
    registerKeybindableAction("space_analyzer", m_actSpaceAnalyzer);
    registerKeybindableAction("dup_finder", m_actDuplicateFinder);
    registerKeybindableAction("help", m_actShowHelp);
    registerKeybindableAction("remote_mount", m_actRemoteMount);
    registerKeybindableAction("cloud_mount", m_actCloudMount);
    registerKeybindableAction("batch_images", m_actImageConvert);
    registerKeybindableAction("folder_image_renamer", m_actFolderImageRenamer);
    registerKeybindableAction("process_manager", m_actProcessManager);
    registerKeybindableAction("vault_encrypt", m_actEncryptVault);
    registerKeybindableAction("vault_decrypt", m_actDecryptVault);
    registerKeybindableAction("shred", m_actSecureShred);
    registerKeybindableAction("checksum", m_actCalculateChecksum);
    registerKeybindableAction("configure_layouts", m_actConfigureFolderLayouts);
    registerKeybindableAction("save_folder_profile", m_actSaveFolderProfileForCurrentDir);
    registerKeybindableAction("configure_age_styles", m_actConfigureAgeStyling);
    registerKeybindableAction("configure_autotags", m_actConfigureAutoTags);
    registerKeybindableAction("play_folder", m_actPlayFolder);
    registerKeybindableAction("queue_folder", m_actQueueFolder);
    registerKeybindableAction("play_queue", m_actPlayQueue);
    registerKeybindableAction("play_collection", m_actPlayCollection);
    registerKeybindableAction("go_smart_home", m_actSmartHome);
}

void MainWindow::setupMenus() {
    m_menuFile = menuBar()->addMenu("File");
    m_menuFile->addAction(m_actNewTab);
    m_menuFile->addAction(m_actCloseTab);
    m_menuFile->addSeparator();
    m_menuFile->addAction(m_actNewFolder);
    m_menuFile->addAction(m_actProperties);
    m_menuFile->addSeparator();
    m_menuFile->addAction("Exit", this, &QWidget::close);

    m_menuEdit = menuBar()->addMenu("Edit");
    m_menuEdit->addAction(m_actCut);
    m_menuEdit->addAction(m_actCopy);
    m_menuEdit->addAction(m_actPaste);
    m_menuEdit->addAction(m_actCopyToSibling);
    m_menuEdit->addAction(m_actMoveToSibling);
    m_menuEdit->addAction(m_actClonePathToSibling);
    m_menuEdit->addSeparator();
    m_menuEdit->addAction(m_actDelete);
    m_menuEdit->addAction(m_actRename);
    m_menuEdit->addAction(m_actEdit);
    m_menuEdit->addAction(m_actBulkRename);
    m_menuEdit->addSeparator();

    m_menuSettings = menuBar()->addMenu("Settings");
    m_menuSettings->addAction(m_actPreferences);
    m_menuSettings->addAction("🔗 File Type Associations...", this, &MainWindow::onFileAssociationsAction);
    m_menuSettings->addAction(m_actBypassFolderProfiles);
    m_menuSettings->addSeparator();

    // Settings -> Folder Profiles & Layouts
    QMenu* menuLayoutSettings = m_menuSettings->addMenu("Folder Profiles & Layouts");
    menuLayoutSettings->addAction(m_actConfigureFolderLayouts);
    menuLayoutSettings->addAction(m_actSaveFolderProfileForCurrentDir);

    QMenu* menuApplyProfileCurrent = menuLayoutSettings->addMenu("Apply Profile Layout to Current Folder");
    connect(menuApplyProfileCurrent, &QMenu::aboutToShow, this, [this, menuApplyProfileCurrent]() {
        menuApplyProfileCurrent->clear();
        for (const auto& r : m_folderRules) {
            if (!r.name.isEmpty()) {
                QString profileName = r.name;
                QAction* act = menuApplyProfileCurrent->addAction(profileName);
                connect(act, &QAction::triggered, this, [this, profileName]() {
                    onApplyProfileToCurrentFolder(profileName);
                });
            }
        }
    });

    menuLayoutSettings->addAction(m_actSaveDefaultProfile);
    menuLayoutSettings->addAction(m_actLoadDefaultProfile);
    menuLayoutSettings->addSeparator();
    menuLayoutSettings->addAction(m_actAutoSaveLayout);

    // Settings -> Themes & Styling
    QMenu* menuThemeSettings = m_menuSettings->addMenu("Themes & Styling");
    menuThemeSettings->addAction(m_actThemeStudio);
    menuThemeSettings->addSeparator();
    menuThemeSettings->addAction(m_actConfigureAgeStyling);
    menuThemeSettings->addAction(m_actToggleAgeColoring);

    // Settings -> Toolbars & Hotkeys
    QMenu* menuControlSettings = m_menuSettings->addMenu("Toolbars & Hotkeys");
    menuControlSettings->addAction(m_actConfigureToolbars);
    menuControlSettings->addAction(m_actConfigureCustomMenus);
    menuControlSettings->addAction(m_actConfigureContextMenu);
    menuControlSettings->addAction(m_actKeybindings);

    // Settings -> Automations & Mounts
    QMenu* menuAutomations = m_menuSettings->addMenu("Automations & Mounts");
    menuAutomations->addAction(m_actConfigureBackupSchedule);
    menuAutomations->addAction(m_actConfigureAutoTags);
    menuAutomations->addAction(m_actConfigureAutoOrganizer);
    menuAutomations->addAction(m_actCreateSmartCollection);
    menuAutomations->addSeparator();
    menuAutomations->addAction(m_actRemoteMountsManager);

    // Settings -> Save/Load Config
    m_menuSettings->addSeparator();
    m_menuSettings->addAction(m_actBackupSettings);
    m_menuSettings->addAction(m_actRestoreSettings);

    m_menuView = menuBar()->addMenu("View");
    m_menuView->addAction(m_actToggleDualPane);
    m_menuView->addAction(m_actToggleHorizontalSplit);
    m_menuView->addAction(m_actTogglePreview);
    m_menuView->addAction(m_actToggleInspector);
    m_menuView->addAction(m_actToggleDrivesToolbar);
    m_menuView->addAction(m_actToggleCenterOps);
    m_menuView->addAction(m_actToggleFavoritesSidebar);
    m_menuView->addAction(m_actToggleConsole);
    m_menuView->addAction(m_actToggleFlatView);
    m_menuView->addAction(m_actShowHiddenFiles);
    m_menuView->addAction(m_actToggleSyncScroll);
    m_menuView->addAction(m_actToggleCasingOverlays);
    
    m_menuView->addSeparator();
    
    QMenu* menuFilterToggles = m_menuView->addMenu("Filter Bars");
    menuFilterToggles->addAction(m_actLeftShowFilterText);
    menuFilterToggles->addAction(m_actLeftShowCategoryButtons);
    menuFilterToggles->addAction(m_actRightShowFilterText);
    menuFilterToggles->addAction(m_actRightShowCategoryButtons);

    QMenu* menuCompareTools = m_menuView->addMenu("Directory Compare & Power Tools");
    menuCompareTools->addAction("⚡ Calculate Subfolder Sizes (Alt+Shift+Enter)", this, [this]() {
        if (m_activePanel) m_activePanel->calculateSelectedFolderSizes();
    });
    menuCompareTools->addAction("⚖️ Start Dual-Pane Directory Compare", this, [this]() {
        if (m_activePanel) m_activePanel->compareDirectoriesWithSibling();
    });
    menuCompareTools->addAction("🧹 Clear Directory Compare", this, [this]() {
        if (m_activePanel) m_activePanel->clearDirectoryCompare();
    });
    menuCompareTools->addAction("🎯 Select by Wildcard / Pattern (Ctrl+Shift+S)", this, [this]() {
        if (m_activePanel) m_activePanel->selectByWildcardPattern();
    });

    QMenu* menuWorkspaces = m_menuView->addMenu("Workspace Sessions");
    menuWorkspaces->addAction("💾 Save Workspace Session...", this, [this]() { saveWorkspacePreset(); });
    menuWorkspaces->addAction("📂 Load Workspace Session...", this, [this]() { loadWorkspacePreset(); });
    menuWorkspaces->addAction("⚙️ Manage Workspace Sessions...", this, [this]() { manageWorkspacePresets(); });

    m_menuView->addAction(m_actAutoSizeColumns);
    m_menuView->addAction(m_actToggleZenMode);
    m_menuView->addAction(m_actToggleToolbarEditMode);
    m_menuView->addSeparator();
    m_menuView->addAction(m_actRefresh);

    m_menuFavorites = menuBar()->addMenu("Favorites");
    m_menuFavorites->installEventFilter(this);
    m_menuDrives = menuBar()->addMenu("Drives");

    m_menuTools = menuBar()->addMenu("Tools");
    m_menuTools->addAction(m_actCommandPalette);
    m_menuTools->addAction(m_actScreenGrab);
    m_menuTools->addAction(m_actAdvancedTagEditor);
    m_menuTools->addSeparator();
    m_menuTools->addAction(m_actCompareSync);
    m_menuTools->addAction(m_actDuplicateFinder);
    m_menuTools->addAction(m_actSpaceAnalyzer);
    m_menuTools->addSeparator();
    m_menuTools->addAction(m_actCalculateChecksum);
    m_menuTools->addAction(m_actSecureShred);
    m_menuTools->addAction(m_actRemoteMount);
    m_menuTools->addAction(m_actCloudMount);
    m_menuTools->addAction(m_actCreateVhd);
    m_menuTools->addAction(m_actImageConvert);
    m_menuTools->addAction(m_actFolderImageRenamer);
    m_menuTools->addAction(m_actProcessManager);
    m_menuTools->addSeparator();
    m_menuTools->addAction(m_actEncryptVault);
    m_menuTools->addAction(m_actDecryptVault);


    m_menuSearch = menuBar()->addMenu("Search");
    m_menuSearch->addAction(m_actAdvancedSearch);
    m_menuSearch->addSeparator();
    m_menuSearch->addAction("Save Current Search as Preset...", this, &MainWindow::onSaveSearchPreset);
    m_menuSearchPresets = m_menuSearch->addMenu("Saved Presets");
    connect(m_menuSearchPresets, &QMenu::aboutToShow, this, &MainWindow::updateSearchPresetsMenu);

    m_menuPlayback = menuBar()->addMenu("Playback");
    m_actPlaybackNowPlaying = m_menuPlayback->addAction("Now Playing: None");
    m_actPlaybackNowPlaying->setEnabled(false);
    m_menuPlayback->addSeparator();
    
    m_actPlaybackPlayPause = m_menuPlayback->addAction("Play / Pause");
    m_actPlaybackPlayPause->setShortcut(Qt::Key_MediaPlay);
    connect(m_actPlaybackPlayPause, &QAction::triggered, this, [this]() {
        if (m_previewPanel) m_previewPanel->onPlayPause();
    });
    
    m_actPlaybackStop = m_menuPlayback->addAction("Stop");
    m_actPlaybackStop->setShortcut(Qt::Key_MediaStop);
    connect(m_actPlaybackStop, &QAction::triggered, this, [this]() {
        if (m_previewPanel) m_previewPanel->onStop();
    });
    
    m_actPlaybackNext = m_menuPlayback->addAction("Next Track");
    m_actPlaybackNext->setShortcut(Qt::Key_MediaNext);
    connect(m_actPlaybackNext, &QAction::triggered, this, [this]() {
        if (m_previewPanel) m_previewPanel->onNextTrack();
    });
    
    m_actPlaybackPrev = m_menuPlayback->addAction("Previous Track");
    m_actPlaybackPrev->setShortcut(Qt::Key_MediaPrevious);
    connect(m_actPlaybackPrev, &QAction::triggered, this, [this]() {
        if (m_previewPanel) m_previewPanel->onPrevTrack();
    });
    
    m_menuPlayback->addSeparator();
    
    m_actPlaybackShuffle = m_menuPlayback->addAction("Shuffle");
    m_actPlaybackShuffle->setCheckable(true);
    connect(m_actPlaybackShuffle, &QAction::triggered, this, [this]() {
        if (m_previewPanel) m_previewPanel->onShuffleToggled();
    });
    
    m_actPlaybackRepeat = m_menuPlayback->addAction("Repeat");
    m_actPlaybackRepeat->setCheckable(true);
    connect(m_actPlaybackRepeat, &QAction::triggered, this, [this]() {
        if (m_previewPanel) m_previewPanel->onRepeatClicked();
    });

    m_menuPlayback->addSeparator();
    m_menuPlayback->addAction(m_actPlayFolder);
    m_menuPlayback->addAction(m_actQueueFolder);
    m_menuPlayback->addAction(m_actPlayQueue);
    m_menuPlayback->addAction(m_actPlayCollection);

    m_menuHelp = menuBar()->addMenu("Help");
    m_menuHelp->addAction(m_actShowHelp);
    
    QAction* actDetailedTooltips = m_menuHelp->addAction("Enable Detailed Hover Tooltips");
    actDetailedTooltips->setCheckable(true);
    QSettings settings("Amifiles", "Amifiles");
    actDetailedTooltips->setChecked(settings.value("help/detailed_tooltips", true).toBool());
    connect(actDetailedTooltips, &QAction::toggled, this, &MainWindow::onToggleDetailedTooltips);

    m_menuHelp->addSeparator();
    m_menuHelp->addAction("About Amifiles", this, [this]() {
        QDialog dlg(this);
        dlg.setWindowTitle("About Amifiles");
        dlg.setFixedSize(460, 260);
        dlg.setStyleSheet(
            "QDialog { background-color: #181825; color: #cdd6f4; border: 1px solid #313244; border-radius: 8px; }"
            "QLabel { color: #cdd6f4; background: transparent; }"
            "QPushButton { background-color: #89b4fa; color: #11111b; font-weight: bold; border: none; border-radius: 6px; padding: 8px 24px; font-size: 12px; }"
            "QPushButton:hover { background-color: #b4befe; }"
        );

        QVBoxLayout* layout = new QVBoxLayout(&dlg);
        layout->setContentsMargins(24, 24, 24, 24);
        layout->setSpacing(12);

        QLabel* titleLabel = new QLabel("<h2>Amifiles v" AMIFILES_VERSION_STRING "</h2>", &dlg);
        titleLabel->setAlignment(Qt::AlignCenter);
        layout->addWidget(titleLabel);

        QLabel* descLabel = new QLabel(
            "<p style='text-align: center; color: #a6adc8; font-size: 13px; margin: 0;'>A modern file manager and media showcase hub for Linux.</p>"
            "<p style='text-align: center; font-weight: bold; color: #89b4fa; font-size: 14px; margin-top: 8px;'>Created by Gemini AI & Dave. Warry</p>"
            "<p style='text-align: center; color: #6c7086; font-size: 11px; margin: 0;'>Dual-pane navigation • Real-time filtering • Theater View • Media metadata & playlists</p>", &dlg);
        descLabel->setWordWrap(true);
        descLabel->setAlignment(Qt::AlignCenter);
        layout->addWidget(descLabel);

        layout->addStretch();

        QHBoxLayout* btnLayout = new QHBoxLayout();
        btnLayout->addStretch();
        QPushButton* okBtn = new QPushButton("OK", &dlg);
        connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
        btnLayout->addWidget(okBtn);
        btnLayout->addStretch();

        layout->addLayout(btnLayout);
        dlg.exec();
    });
}

void MainWindow::setupToolbars() {
    rebuildToolBars();
}

void MainWindow::onPanelActivated(FilePanel* panel) {
    if (m_activePanel != panel) {
        m_activePanel = panel;
        if (m_terminalPanel && m_activePanel) {
            m_terminalPanel->syncDirectory(m_activePanel->currentPath());
        }
        
        FilePanel* lp = leftPanel();
        FilePanel* rp = rightPanel();
        if (lp) lp->setActive(m_activePanel == lp);
        if (rp) rp->setActive(m_activePanel == rp);

        // Sync visible filter controls to active panel's state
        if (lp && rp) {
            if (m_activePanel == lp) {
                if (!lp->isFilterTextBarVisible() && rp->isFilterTextBarVisible()) {
                    rp->syncFilterText(lp->filterText());
                }
                if (!lp->isCategoryButtonsVisible() && rp->isCategoryButtonsVisible()) {
                    rp->syncFilterType(lp->proxyModel()->filterType());
                }
            } else { // right is active
                if (!rp->isFilterTextBarVisible() && lp->isFilterTextBarVisible()) {
                    lp->syncFilterText(rp->filterText());
                }
                if (!rp->isCategoryButtonsVisible() && lp->isCategoryButtonsVisible()) {
                    lp->syncFilterType(rp->proxyModel()->filterType());
                }
            }
        }

        QString selectedFile = m_activePanel->activeFilePath();
        if (m_activePanel->selectedPaths().isEmpty()) {
            QString artPath = m_activePanel->folderArtPath();
            if (!artPath.isEmpty()) {
                onFolderArtDetected(artPath);
            } else {
                onFileSelected(""); 
            }
        } else {
            onFileSelected(selectedFile);
        }
        // Sync the flat view menu checkbox state
        if (m_actToggleFlatView) {
            m_actToggleFlatView->blockSignals(true);
            m_actToggleFlatView->setChecked(m_activePanel->isFlatViewEnabled());
            m_actToggleFlatView->blockSignals(false);
        }
        if (m_activePanel) {
            applyFolderRules(m_activePanel->currentPath(), m_activePanel);
            m_activePanel->updateThemeMusic();
        }
        onActivePanelViewModeChanged();
    }
}

void MainWindow::onFileSelected(const QString& filePath) {
    if (sender() != m_activePanel) return;

    if (m_activePanel) {
        int vm = m_activePanel->viewModeIndex();
        if (vm == 8 || vm == 9 || vm == 10) {
            return;
        }
    }

    // Do not interrupt active media playback (playing or paused) unless Auto-Preview is enabled
    if (m_previewPanel->player() && m_previewPanel->player()->playbackState() != QMediaPlayer::StoppedState) {
        if (!m_previewPanel->isAutoPreviewEnabled()) {
            return;
        }
    }

    if (filePath.isEmpty()) {
        m_previewPanel->clearPreview();
    } else {
        m_previewPanel->previewFile(filePath, m_activePanel->selectedPaths());
    }
    updateMiniPlayer();
}

void MainWindow::onPreviewFileSaved(const QString& tempPath) {
    if (m_activePanel) {
        m_activePanel->writeTempFileToArchive(tempPath);
    }
}

void MainWindow::onFolderArtDetected(const QString& artPath) {
    if (sender() != m_activePanel) return;

    if (m_activePanel) {
        int vm = m_activePanel->viewModeIndex();
        if (vm == 8 || vm == 9 || vm == 10) {
            return;
        }
    }

    // Do not interrupt active media playback (playing or paused)
    if (m_previewPanel->player() && m_previewPanel->player()->playbackState() != QMediaPlayer::StoppedState) {
        return;
    }

    if (artPath.isEmpty()) {
        m_previewPanel->clearPreview();
    } else {
        m_previewPanel->previewFolderArt(artPath, m_activePanel->currentPath());
    }
    updateMiniPlayer();
}

void MainWindow::onPathChanged(const QString& path) {
    if (m_terminalPanel) {
        QSettings settings("Amifiles", "Amifiles");
        if (settings.value("terminal/auto_cd_on_navigate", true).toBool()) {
            m_terminalPanel->syncDirectory(path);
        }
    }
    applyFolderRules(path);
    if (m_activePanel) {
        m_activePanel->updateThemeMusic();
    }
    addToRecentFolders(path);
    refreshAllDashboards();
}

void MainWindow::onToggleDualPane(bool checked) {
    m_isDualPane = checked;
    if (m_rightTabWidget) m_rightTabWidget->setVisible(checked);
    if (m_tbCenterOps) {
        m_tbCenterOps->setVisible(!m_zenMode && checked && m_actToggleCenterOps->isChecked());
    }
    
    if (!checked && m_activePanel && m_rightTabWidget && m_rightTabWidget->indexOf(m_activePanel) != -1) {
        onPanelActivated(leftPanel());
    }

    if (!m_isApplyingFolderProfile) {
        QSettings settings("Amifiles", "Amifiles");
        settings.setValue("preferences/dual_pane", checked);
        updateActiveRuleLayoutSetting("dualPaneActive", checked);
    }

    queueAdjustSplitterSizes();
    if (checked) {
        QTimer::singleShot(50, this, &MainWindow::apply5050Layouts);
    }
}

void MainWindow::onTogglePreview(bool checked) {
    m_previewDockAutoShownForPlayback = false;
    QSettings settings("Amifiles", "Amifiles");
    bool integrateTabs = settings.value("preview/integrate_inspector_tabs", true).toBool();
    if (integrateTabs && m_inspectorDock) {
        m_inspectorDock->hide();
    }
    if (m_previewDock) {
        m_previewDock->setVisible(checked);
    }
    queueAdjustSplitterSizes();
    if (checked) {
        QTimer::singleShot(50, this, &MainWindow::apply5050Layouts);
    }
    if (!m_isApplyingFolderProfile) {
        updateActiveRuleLayoutSetting("previewVisible", checked);
    }
}

void MainWindow::updateMiniPlayer() {
    QMediaPlayer* player = m_previewPanel ? m_previewPanel->player() : nullptr;
    if (!player) return;
    
    QUrl source = player->source();
    QString path = source.toLocalFile();
    QFileInfo info(path);
    QString trackName = info.fileName();
    
    if (trackName.isEmpty()) {
        trackName = "None";
    }
    
    // Update Menu Bar Playback Actions
    if (m_actPlaybackNowPlaying) {
        m_actPlaybackNowPlaying->setText("Now Playing: " + trackName);
    }
    if (m_actPlaybackShuffle) {
        m_actPlaybackShuffle->setChecked(m_previewPanel->isShuffleEnabled());
    }
    if (m_actPlaybackRepeat) {
        m_actPlaybackRepeat->setChecked(m_previewPanel->repeatMode() > 0);
    }
    
    // Update System Tray Menu Title & Tooltip
    if (m_trayMenu) {
        QList<QAction*> actions = m_trayMenu->actions();
        if (!actions.isEmpty()) {
            actions.first()->setText("Now Playing: " + trackName);
        }
    }
    if (m_trayIcon) {
        m_trayIcon->setToolTip("Amifiles - Now Playing: " + trackName);
    }
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);

    // Adaptive Responsive Panels Collapsing
    int w = width();
    if (w < 850) {
        // Collapse preview dock if visible
        if (m_previewDock && m_previewDock->isVisible()) {
            m_wasPreviewPriorToCollapse = true;
            m_actTogglePreview->setChecked(false);
            onTogglePreview(false);
        }
        // Collapse dual pane if active
        if (m_isDualPane) {
            m_wasDualPanePriorToCollapse = true;
            m_actToggleDualPane->setChecked(false);
            onToggleDualPane(false);
        }
    } else if (w >= 1000) {
        // Restore preview dock if it was collapsed automatically
        if (m_wasPreviewPriorToCollapse && m_previewDock && !m_previewDock->isVisible()) {
            m_wasPreviewPriorToCollapse = false;
            m_actTogglePreview->setChecked(true);
            onTogglePreview(true);
        }
        // Restore dual pane if it was collapsed automatically
        if (m_wasDualPanePriorToCollapse && !m_isDualPane) {
            m_wasDualPanePriorToCollapse = false;
            m_actToggleDualPane->setChecked(true);
            onToggleDualPane(true);
        }
    }
    queueAdjustSplitterSizes();
}

void MainWindow::onToggleAgeColoring(bool checked) {
    m_ageColoringEnabled = checked;
    for (int i = 0; i < m_leftTabWidget->count(); ++i) {
        FilePanel* panel = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
        if (panel) {
            panel->proxyModel()->setAgeColoringEnabled(checked);
            panel->refresh();
        }
    }
    for (int i = 0; i < m_rightTabWidget->count(); ++i) {
        FilePanel* panel = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
        if (panel) {
            panel->proxyModel()->setAgeColoringEnabled(checked);
            panel->refresh();
        }
    }
}

void MainWindow::onConfigureAgeStyling() {
    AgeStylingDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        for (int i = 0; i < m_leftTabWidget->count(); ++i) {
            FilePanel* panel = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
            if (panel) {
                panel->proxyModel()->loadAgeRules();
                panel->refresh();
            }
        }
        for (int i = 0; i < m_rightTabWidget->count(); ++i) {
            FilePanel* panel = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
            if (panel) {
                panel->proxyModel()->loadAgeRules();
                panel->refresh();
            }
        }
    }
}

// Router Slots
void MainWindow::onCopyAction() {
    QWidget* focusWidget = QApplication::focusWidget();
    if (focusWidget && (qobject_cast<QLineEdit*>(focusWidget) || qobject_cast<QTextEdit*>(focusWidget) || qobject_cast<QPlainTextEdit*>(focusWidget))) {
        QKeyEvent* event = new QKeyEvent(QEvent::KeyPress, Qt::Key_C, Qt::ControlModifier, "c");
        QCoreApplication::postEvent(focusWidget, event);
        return;
    }
    if (m_activePanel) m_activePanel->onCopy();
}

void MainWindow::onCutAction() {
    QWidget* focusWidget = QApplication::focusWidget();
    if (focusWidget && (qobject_cast<QLineEdit*>(focusWidget) || qobject_cast<QTextEdit*>(focusWidget) || qobject_cast<QPlainTextEdit*>(focusWidget))) {
        QKeyEvent* event = new QKeyEvent(QEvent::KeyPress, Qt::Key_X, Qt::ControlModifier, "x");
        QCoreApplication::postEvent(focusWidget, event);
        return;
    }
    if (m_activePanel) m_activePanel->onCut();
}

void MainWindow::onPasteAction() {
    QWidget* focusWidget = QApplication::focusWidget();
    if (focusWidget && (qobject_cast<QLineEdit*>(focusWidget) || qobject_cast<QTextEdit*>(focusWidget) || qobject_cast<QPlainTextEdit*>(focusWidget))) {
        QKeyEvent* event = new QKeyEvent(QEvent::KeyPress, Qt::Key_V, Qt::ControlModifier, "v");
        QCoreApplication::postEvent(focusWidget, event);
        return;
    }
    if (m_activePanel) m_activePanel->onPaste();
}

void MainWindow::onDeleteAction() {
    if (m_activePanel) m_activePanel->onDelete();
}

void MainWindow::onRenameAction() {
    if (m_activePanel) m_activePanel->onRename();
}

void MainWindow::onEditAction() {
    if (!m_activePanel) return;
    QString filePath = m_activePanel->activeFilePath();
    if (filePath.isEmpty() || QFileInfo(filePath).isDir()) return;

    TextEditorDialog dlg(filePath, this);
    dlg.exec();
    m_activePanel->refresh();
}

void MainWindow::onNewFolderAction() {
    if (m_activePanel) m_activePanel->onNewFolder();
}

void MainWindow::onShowPropertiesAction() {
    if (m_activePanel) m_activePanel->onShowProperties();
}

void MainWindow::onRefreshAction() {
    if (m_activePanel) m_activePanel->refresh();
}

void MainWindow::onBulkRenameAction() {
    if (!m_activePanel) return;
    QStringList selected = m_activePanel->selectedPaths();
    if (selected.isEmpty()) {
        QMessageBox::information(this, "Bulk Rename", "Please select one or more files in the active display pane first.");
        return;
    }
    
    BulkRenameDialog dlg(selected, this);
    if (dlg.exec() == QDialog::Accepted) {
        if (leftPanel()) leftPanel()->refresh();
        if (rightPanel()) rightPanel()->refresh();
    }
}

void MainWindow::onQuickRenameAction(const QString& caseType) {
    if (!m_activePanel) return;
    QStringList selected = m_activePanel->selectedPaths();
    if (selected.isEmpty()) {
        statusBar()->showMessage("No files selected for quick renaming.", 3000);
        return;
    }
    
    int renamedCount = 0;
    int failureCount = 0;
    for (const QString& oldPath : selected) {
        QFileInfo info(oldPath);
        if (info.isDir()) continue;
        
        QString name = info.completeBaseName();
        QString ext = info.suffix();
        if (!ext.isEmpty()) ext = "." + ext;
        
        if (caseType == "UPPERCASE") {
            name = name.toUpper();
        } else if (caseType == "lowercase") {
            name = name.toLower();
        } else if (caseType == "TitleCase") {
            QStringList words = name.split(' ', Qt::SkipEmptyParts);
            for (int i = 0; i < words.size(); ++i) {
                QString w = words[i];
                if (!w.isEmpty()) {
                    words[i] = w.at(0).toUpper() + w.mid(1).toLower();
                }
            }
            name = words.join(' ');
        } else if (caseType == "SentenceCase") {
            if (!name.isEmpty()) {
                name = name.at(0).toUpper() + name.mid(1).toLower();
            }
        }
        
        QString newName = name + ext;
        QString newPath = info.dir().filePath(newName);
        if (oldPath != newPath) {
            if (QFile::exists(newPath)) {
                failureCount++;
                continue;
            }
            if (QFile::rename(oldPath, newPath)) {
                renamedCount++;
            } else {
                failureCount++;
            }
        }
    }
    
    m_activePanel->refresh();
    statusBar()->showMessage(QString("Quick renamed %1 files (%2 failures).").arg(renamedCount).arg(failureCount), 3000);
}

void MainWindow::onCopyToSiblingAction() {
    if (!m_activePanel) return;
    FilePanel* destPanel = (m_activePanel == leftPanel()) ? rightPanel() : leftPanel();
    if (!destPanel) return;

    QStringList paths = m_activePanel->selectedPaths();
    if (paths.isEmpty()) {
        QMessageBox::information(this, "Copy to Sibling", "Please select one or more items in the active display pane first.");
        return;
    }

    QString destDir = destPanel->currentPath();
    if (destDir.isEmpty()) return;

    auto button = QMessageBox::question(this, "Confirm Copy",
                                         QString("Copy the %1 selected item(s) to %2?")
                                         .arg(paths.size()).arg(destDir),
                                         QMessageBox::Yes | QMessageBox::No);
    if (button == QMessageBox::Yes) {
        if (destPanel->isArchiveViewActive()) {
            QMessageBox::warning(this, "Archive Write Unsupported", "Directly copying to a closed archive VFS from opposite pane is not supported. Please paste inside the active VFS instead.");
            return;
        }
        
        CopyQueueManager::instance().queueCopy(paths, destDir, false, this);
    }
}

void MainWindow::onMoveToSiblingAction() {
    if (!m_activePanel) return;
    FilePanel* destPanel = (m_activePanel == leftPanel()) ? rightPanel() : leftPanel();
    if (!destPanel) return;

    QStringList paths = m_activePanel->selectedPaths();
    if (paths.isEmpty()) {
        QMessageBox::information(this, "Move to Sibling", "Please select one or more items in the active display pane first.");
        return;
    }

    QString destDir = destPanel->currentPath();
    if (destDir.isEmpty()) return;

    auto button = QMessageBox::question(this, "Confirm Move",
                                         QString("Move the %1 selected item(s) to %2?")
                                         .arg(paths.size()).arg(destDir),
                                         QMessageBox::Yes | QMessageBox::No);
    if (button == QMessageBox::Yes) {
        if (destPanel->isArchiveViewActive()) {
            QMessageBox::warning(this, "Archive Write Unsupported", "Directly moving to a closed archive VFS from opposite pane is not supported. Please paste inside the active VFS instead.");
            return;
        }
        
        CopyQueueManager::instance().queueCopy(paths, destDir, true, this);
    }
}

void MainWindow::onFavoriteTriggered() {
    QAction* act = qobject_cast<QAction*>(sender());
    if (act && m_activePanel) {
        QString path = act->data().toString();
        m_activePanel->setPath(path);
    }
}

void MainWindow::updateFavoritesMenu() {
    m_menuFavorites->clear();
    
    QAction* actAdd = m_menuFavorites->addAction("Add Current Directory to Favorites");
    connect(actAdd, &QAction::triggered, this, [this]() {
        if (m_activePanel) {
            FavoritesManager::instance().addFavorite(m_activePanel->currentPath());
        }
    });

    m_menuFavorites->addAction("Configure Dynamic Bookmarks...", this, &MainWindow::onConfigureDynamicBookmarks);

    QStringList favs = FavoritesManager::instance().getFavorites();

    m_menuFavorites->addSeparator();

    if (favs.isEmpty()) {
        QAction* actNone = m_menuFavorites->addAction("(No Favorites Configured)");
        actNone->setEnabled(false);
    } else {
        for (const QString& path : favs) {
            QAction* actFav = m_menuFavorites->addAction(QDir::toNativeSeparators(path));
            actFav->setData(path);
            connect(actFav, &QAction::triggered, this, &MainWindow::onFavoriteTriggered);
        }
    }

    m_menuFavorites->addSeparator();
    QAction* actHeader = m_menuFavorites->addAction("⭐ Dynamic Bookmarks:");
    actHeader->setEnabled(false);
    
    QStringList dynamicPaths = FavoritesManager::instance().getEvaluatedDynamicPaths();
    if (dynamicPaths.isEmpty()) {
        QAction* actNone = m_menuFavorites->addAction("(No Dynamic Matches)");
        actNone->setEnabled(false);
    } else {
        for (const QString& path : dynamicPaths) {
            QAction* actFav = m_menuFavorites->addAction(QDir::toNativeSeparators(path));
            actFav->setData(path);
            connect(actFav, &QAction::triggered, this, &MainWindow::onFavoriteTriggered);
        }
    }

    m_menuFavorites->addSeparator();
    m_menuFavorites->addAction("Folder Profiles & Layouts...", this, &MainWindow::onConfigureFolderLayouts);

    if (!m_folderRules.isEmpty()) {
        QMenu* menuProfiles = m_menuFavorites->addMenu("Load Layout Profile...");
        for (const FolderLayoutRule& r : m_folderRules) {
            QAction* actLoad = menuProfiles->addAction(r.name);
            connect(actLoad, &QAction::triggered, this, [this, r]() {
                applyProfile(r);
            });
        }
    }
}

void MainWindow::updateDrivesList() {
    if (!m_menuDrives || !m_tbDrives) return;

    m_menuDrives->clear();
    m_tbDrives->clear();

    QStyle* style = QApplication::style();

    // 1. Add static "Refresh Drives" action
    QAction* actRefresh = new QAction(style->standardIcon(QStyle::SP_BrowserReload), "Refresh Drives", m_menuDrives);
    connect(actRefresh, &QAction::triggered, this, &MainWindow::updateDrivesList);
    m_menuDrives->addAction(actRefresh);
    m_tbDrives->addAction(actRefresh);

    m_menuDrives->addSeparator();
    m_tbDrives->addSeparator();

    // 2. Fetch mounted volumes
    QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
    
    // Sort volumes by root path to be neat
    std::sort(volumes.begin(), volumes.end(), [](const QStorageInfo& a, const QStorageInfo& b) {
        return a.rootPath() < b.rootPath();
    });

    // Helper lambda to add a shortcut option
    auto addShortcutOption = [this, style](const QString& name, const QString& path, const QString& themeIconName, QStyle::StandardPixmap fallbackPixmap) {
        if (path.isEmpty()) return;
        QIcon icon = QIcon::fromTheme(themeIconName);
        if (icon.isNull()) {
            icon = style->standardIcon(fallbackPixmap);
        }

        // Menu action
        QAction* actMenu = m_menuDrives->addAction(icon, QString("%1 (%2)").arg(name).arg(QDir::toNativeSeparators(path)));
        connect(actMenu, &QAction::triggered, this, [this, path]() {
            if (m_activePanel) m_activePanel->setPath(path);
        });

        // Toolbar action
        QAction* actTb = m_tbDrives->addAction(icon, name);
        actTb->setToolTip(QString("Navigate to %1").arg(QDir::toNativeSeparators(path)));
        actTb->setProperty("type", "custom");
        actTb->setProperty("name", name);
        actTb->setProperty("icon", themeIconName);
        actTb->setProperty("command", "@internal:Go " + path);
        actTb->setProperty("is_dynamic_drive", true);
        actTb->setProperty("path", path);
        connect(actTb, &QAction::triggered, this, [this, path]() {
            if (m_activePanel) m_activePanel->setPath(path);
        });
    };

    // Helper lambda to add a drive option
    auto addDriveOption = [this, style](const QString& name, const QString& path, QStyle::StandardPixmap iconPixmap) {
        QIcon icon = style->standardIcon(iconPixmap);

        // Menu action
        QAction* actMenu = m_menuDrives->addAction(icon, QString("%1 (%2)").arg(name).arg(QDir::toNativeSeparators(path)));
        connect(actMenu, &QAction::triggered, this, [this, path]() {
            if (m_activePanel) m_activePanel->setPath(path);
        });

        // Toolbar action
        QAction* actTb = m_tbDrives->addAction(icon, name);
        actTb->setToolTip(QString("Navigate to %1").arg(QDir::toNativeSeparators(path)));
        actTb->setProperty("type", "custom");
        actTb->setProperty("name", name);
        actTb->setProperty("icon", "drive-harddisk");
        actTb->setProperty("command", "@internal:Go " + path);
        actTb->setProperty("is_dynamic_drive", true);
        actTb->setProperty("path", path);
        connect(actTb, &QAction::triggered, this, [this, path]() {
            if (m_activePanel) m_activePanel->setPath(path);
        });
    };

    // Helper to get standard paths safely with home subdirectory fallback
    auto getSafeShortcutPath = [](QStandardPaths::StandardLocation location, const QString& fallbackFolderName) {
        QString path = QStandardPaths::writableLocation(location);
        if (path.isEmpty() || path == QDir::homePath()) {
            QString testPath = QDir(QDir::homePath()).filePath(fallbackFolderName);
            if (QDir(testPath).exists()) {
                return testPath;
            }
        }
        return path;
    };

    // Add common shortcuts
    addShortcutOption("Home", QDir::homePath(), "user-home", QStyle::SP_DirHomeIcon);
    addShortcutOption("Desktop", getSafeShortcutPath(QStandardPaths::DesktopLocation, "Desktop"), "user-desktop", QStyle::SP_DirIcon);
    addShortcutOption("Documents", getSafeShortcutPath(QStandardPaths::DocumentsLocation, "Documents"), "folder-documents", QStyle::SP_DirIcon);
    addShortcutOption("Downloads", getSafeShortcutPath(QStandardPaths::DownloadLocation, "Downloads"), "folder-download", QStyle::SP_DirIcon);
    addShortcutOption("Pictures", getSafeShortcutPath(QStandardPaths::PicturesLocation, "Pictures"), "folder-pictures", QStyle::SP_DirIcon);
    addShortcutOption("Music", getSafeShortcutPath(QStandardPaths::MusicLocation, "Music"), "folder-music", QStyle::SP_DirIcon);
    addShortcutOption("Videos", getSafeShortcutPath(QStandardPaths::MoviesLocation, "Videos"), "folder-videos", QStyle::SP_DirIcon);

    m_menuDrives->addSeparator();
    m_tbDrives->addSeparator();

    // List of added paths to avoid duplicates
    QStringList addedPaths;
    addedPaths.append(QDir::homePath());
    auto addPathSafe = [&addedPaths](const QString& path) {
        if (!path.isEmpty()) addedPaths.append(path);
    };
    addPathSafe(getSafeShortcutPath(QStandardPaths::DesktopLocation, "Desktop"));
    addPathSafe(getSafeShortcutPath(QStandardPaths::DocumentsLocation, "Documents"));
    addPathSafe(getSafeShortcutPath(QStandardPaths::DownloadLocation, "Downloads"));
    addPathSafe(getSafeShortcutPath(QStandardPaths::PicturesLocation, "Pictures"));
    addPathSafe(getSafeShortcutPath(QStandardPaths::MusicLocation, "Music"));
    addPathSafe(getSafeShortcutPath(QStandardPaths::MoviesLocation, "Videos"));

    for (const QStorageInfo& volume : volumes) {
        if (!volume.isValid() || !volume.isReady()) continue;

        QString path = volume.rootPath();
        
        // Filter out duplicates or internal system mounts to keep the list clean
        if (addedPaths.contains(path)) continue;

        bool isActiveMount = false;
        bool isRemoteMount = false;
        QList<ActiveMount> activeMounts = RemoteMountManager::getActiveMounts();
        for (const auto& am : activeMounts) {
            if (am.path == path) {
                isActiveMount = true;
                if (!am.type.startsWith("ISO|") && !am.type.startsWith("VHD|")) {
                    isRemoteMount = true;
                }
                break;
            }
        }

        if (isRemoteMount) continue;

        bool isPhysicalDrive = path == "/" ||
                               path.startsWith("/media/") ||
                               path.startsWith("/mnt/") ||
                               path.startsWith("/run/media/") ||
                               isActiveMount;

        if (!isPhysicalDrive) continue;

        QString name = volume.displayName();
        if (name.isEmpty()) {
            name = volume.name();
        }
        if (name.isEmpty() || name == "/") {
            name = (path == "/") ? "Root (/) " : QFileInfo(path).fileName();
        }

        bool isCd = (volume.fileSystemType().toLower() == "iso9660" || volume.fileSystemType().toLower() == "udf");
        if (!isCd) {
            for (const auto& am : activeMounts) {
                if (am.path == path && am.type.startsWith("ISO|")) {
                    isCd = true;
                    break;
                }
            }
        }

        addDriveOption(name, path, isCd ? QStyle::SP_DriveCDIcon : QStyle::SP_DriveHDIcon);
        addedPaths.append(path);
    }

    // 3. Add remote mounts from settings
    QSettings settings("Amifiles", "Amifiles");
    settings.beginGroup("RemoteMounts");
    QStringList keys = settings.allKeys();
    if (!keys.isEmpty()) {
        m_menuDrives->addSeparator();
        m_tbDrives->addSeparator();
        
        QList<ActiveMount> activeMounts = RemoteMountManager::getActiveMounts();
        
        for (const QString& label : keys) {
            QString mountedPath = settings.value(label).toString();
            if (addedPaths.contains(mountedPath)) continue;

            bool isRemote = false;
            if (mountedPath.startsWith("/run/user/") && mountedPath.contains("/gvfs/")) {
                isRemote = true;
            } else if (mountedPath.contains("CloudMounts") || mountedPath.startsWith(QDir::homePath() + "/CloudMounts")) {
                isRemote = true;
            } else if (mountedPath.startsWith("ftp://") || mountedPath.startsWith("sftp://") || mountedPath.startsWith("smb://")) {
                isRemote = true;
            }

            bool isActive = false;
            if (isRemote) {
                if (mountedPath.startsWith("/run/user/") && mountedPath.contains("/gvfs/")) {
                    int gvfsIdx = mountedPath.indexOf("/gvfs/");
                    if (gvfsIdx != -1) {
                        QString gvfsRoot = mountedPath.left(gvfsIdx + 6);
                        QString sub = mountedPath.mid(gvfsIdx + 6);
                        QString firstPart = sub.split('/').first();
                        if (!firstPart.isEmpty()) {
                            QDir gvfsDir(gvfsRoot);
                            if (gvfsDir.exists() && gvfsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot).contains(firstPart)) {
                                isActive = true;
                            }
                        }
                    }
                } else {
                    for (const auto& am : activeMounts) {
                        if (am.path == mountedPath) {
                            isActive = true;
                            break;
                        }
                    }
                }
            } else {
                isActive = QDir(mountedPath).exists();
            }

            if (isActive) {
                addShortcutOption(label, mountedPath, "folder-remote", QStyle::SP_DirLinkIcon);
                addedPaths.append(mountedPath);
            }
        }
    }
    settings.endGroup();

    // 4. Add drag-and-drop user shortcuts from settings
    settings.beginGroup("DrivesShortcuts");
    QStringList shortcutKeys = settings.allKeys();
    if (!shortcutKeys.isEmpty()) {
        m_menuDrives->addSeparator();
        m_tbDrives->addSeparator();
        
        QList<ActiveMount> activeMounts = RemoteMountManager::getActiveMounts();
        
        for (const QString& label : shortcutKeys) {
            QString path = settings.value(label).toString();

            bool isRemote = false;
            if (path.startsWith("/run/user/") && path.contains("/gvfs/")) {
                isRemote = true;
            } else if (path.contains("CloudMounts") || path.startsWith(QDir::homePath() + "/CloudMounts")) {
                isRemote = true;
            } else if (path.startsWith("ftp://") || path.startsWith("sftp://") || path.startsWith("smb://")) {
                isRemote = true;
            }

            bool isActive = false;
            if (isRemote) {
                if (path.startsWith("/run/user/") && path.contains("/gvfs/")) {
                    int gvfsIdx = path.indexOf("/gvfs/");
                    if (gvfsIdx != -1) {
                        QString gvfsRoot = path.left(gvfsIdx + 6);
                        QString sub = path.mid(gvfsIdx + 6);
                        QString firstPart = sub.split('/').first();
                        if (!firstPart.isEmpty()) {
                            QDir gvfsDir(gvfsRoot);
                            if (gvfsDir.exists() && gvfsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot).contains(firstPart)) {
                                isActive = true;
                            }
                        }
                    }
                } else {
                    for (const auto& am : activeMounts) {
                        if (am.path == path) {
                            isActive = true;
                            break;
                        }
                    }
                }
            } else {
                isActive = QDir(path).exists();
            }

            if (isActive) {
                QIcon icon = getFolderIcon(label);

                // Menu action
                QAction* actMenu = m_menuDrives->addAction(icon, QString("%1 (%2)").arg(label).arg(QDir::toNativeSeparators(path)));
                connect(actMenu, &QAction::triggered, this, [this, path]() {
                    if (m_activePanel) m_activePanel->setPath(path);
                });

                // Toolbar action
                QAction* actTb = m_tbDrives->addAction(icon, label);
                actTb->setToolTip(QString("Navigate to %1").arg(QDir::toNativeSeparators(path)));
                actTb->setData(label); // Store label for deletion
                actTb->setProperty("type", "custom");
                actTb->setProperty("name", label);
                actTb->setProperty("icon", "folder");
                actTb->setProperty("command", "@internal:Go " + path);
                actTb->setProperty("is_dynamic_drive", true);
                connect(actTb, &QAction::triggered, this, [this, path]() {
                    if (m_activePanel) m_activePanel->setPath(path);
                });
            }
        }
    }
    settings.endGroup();

    // 5. Load and append custom user items (non-drive/shortcuts) saved in JSON for the drive toolbar
    QString jsonStr = settings.value("custom_toolbars_v1").toString();
    QJsonArray arr;
    if (!jsonStr.isEmpty()) {
        arr = QJsonDocument::fromJson(jsonStr.toUtf8()).array();
    } else {
        arr = ToolbarEditorDialog::getDefaultToolbarsJson();
    }
    
    QJsonObject tbObj;
    bool found = false;
    for (int i = 0; i < arr.size(); ++i) {
        QJsonObject obj = arr[i].toObject();
        if (obj["id"].toString() == "tb_drives" || obj["id"].toString() == "drivesToolBar") {
            tbObj = obj;
            found = true;
            break;
        }
    }
    if (found) {
        QJsonArray itemsArr = tbObj["items"].toArray();
        for (int j = 0; j < itemsArr.size(); ++j) {
            QJsonObject itemObj = itemsArr[j].toObject();
            QString type = itemObj["type"].toString();
            QString itemName = itemObj["name"].toString();
            QString itemIcon = itemObj["icon"].toString();

            auto hasDynamicAction = [this](const QString& name, const QString& cmd) -> bool {
                for (QAction* act : m_tbDrives->actions()) {
                    if (act->property("is_dynamic_drive").toBool() || act->text() == "Refresh Drives") {
                        if (act->text() == name) return true;
                        if (!cmd.isEmpty() && act->property("command").toString() == cmd) return true;
                    }
                }
                return false;
            };

            if (type == "separator") {
                m_tbDrives->addSeparator();
            } else if (type == "internal") {
                QString actId = itemObj["id"].toString();
                if (hasDynamicAction(itemName, "")) continue;
                QAction* internalAct = findInternalAction(actId);
                if (internalAct) {
                    QAction* customAct = new QAction(m_tbDrives);
                    customAct->setText(itemName.isEmpty() ? internalAct->text() : itemName);
                    QIcon qicon;
                    if (!itemIcon.isEmpty()) {
                        if (itemIcon.startsWith("theme:")) qicon = QIcon::fromTheme(itemIcon.mid(6));
                        else if (QFileInfo(itemIcon).exists()) qicon = QIcon(itemIcon);
                        else qicon = QIcon::fromTheme(itemIcon);
                    } else {
                        qicon = internalAct->icon();
                    }
                    customAct->setProperty("type", "internal");
                    customAct->setProperty("id", actId);
                    customAct->setProperty("name", itemName.isEmpty() ? internalAct->text() : itemName);
                    customAct->setProperty("icon", itemIcon);
                    customAct->setIcon(qicon);
                    connect(customAct, &QAction::triggered, internalAct, &QAction::trigger);
                    m_tbDrives->addAction(customAct);
                }
            } else if (type == "custom") {
                QString command = itemObj["command"].toString();
                if (hasDynamicAction(itemName, command)) continue;
                QAction* customAct = new QAction(m_tbDrives);
                customAct->setText(itemName);
                QIcon qicon;
                if (!itemIcon.isEmpty()) {
                    if (itemIcon.startsWith("theme:")) qicon = QIcon::fromTheme(itemIcon.mid(6));
                    else if (QFileInfo(itemIcon).exists()) qicon = QIcon(itemIcon);
                    else qicon = QIcon::fromTheme(itemIcon);
                } else {
                    qicon = QIcon::fromTheme("system-run");
                }
                customAct->setProperty("type", "custom");
                customAct->setProperty("name", itemName);
                customAct->setProperty("icon", itemIcon);
                customAct->setProperty("command", command);
                customAct->setIcon(qicon);
                connect(customAct, &QAction::triggered, this, [this, command]() {
                    executeCustomCommand(command);
                });
                m_tbDrives->addAction(customAct);
            }
        }
    }
}

void MainWindow::onToggleDrivesMenu(bool checked) {
    if (m_menuDrives) {
        m_menuDrives->menuAction()->setVisible(checked);
    }
    // Save to settings
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("drives/menu_visible", checked);
}

void MainWindow::onToggleDrivesToolbar(bool checked) {
    if (m_tbDrives) {
        m_tbDrives->setVisible(!m_zenMode && checked);
    }
    if (!m_isApplyingFolderProfile) {
        QSettings settings("Amifiles", "Amifiles");
        settings.setValue("drives/toolbar_visible", checked);
        updateActiveRuleLayoutSetting("drivesToolbarVisible", checked);
    }
}

void MainWindow::onMutePreview(bool checked) {
    if (m_previewPanel) {
        m_previewPanel->setMuted(checked);
    }
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("preview/muted", checked);
}

void MainWindow::onToggleArchiveNav(bool checked) {
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("preferences/archive_nav", checked);
    for (int i = 0; i < m_leftTabWidget->count(); ++i) {
        FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
        if (p) p->refresh();
    }
    for (int i = 0; i < m_rightTabWidget->count(); ++i) {
        FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
        if (p) p->refresh();
    }
}

void MainWindow::onToggleArchiveWrite(bool checked) {
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("preferences/archive_write", checked);
    for (int i = 0; i < m_leftTabWidget->count(); ++i) {
        FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
        if (p) p->refresh();
    }
    for (int i = 0; i < m_rightTabWidget->count(); ++i) {
        FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
        if (p) p->refresh();
    }
}

void MainWindow::onToggleHorizontalSplit(bool checked) {
    if (!m_isApplyingFolderProfile) {
        QSettings settings("Amifiles", "Amifiles");
        settings.setValue("preferences/horizontal_split", checked);
        updateActiveRuleLayoutSetting("horizontalSplitActive", checked);
    }
    if (m_dualSplitter) {
        if (checked) {
            m_dualSplitter->setOrientation(Qt::Vertical);
            if (m_tbCenterOps) {
                m_tbCenterOps->setFixedWidth(QWIDGETSIZE_MAX);
                m_tbCenterOps->setFixedHeight(38);
                if (m_tbCenterOpsSeparator) {
                    m_tbCenterOpsSeparator->setFrameShape(QFrame::VLine);
                    m_tbCenterOpsSeparator->setStyleSheet("background-color: #45475a; max-width: 1px; max-height: 30px;");
                }
                if (QBoxLayout* l = qobject_cast<QBoxLayout*>(m_tbCenterOps->layout())) {
                    l->setDirection(QBoxLayout::LeftToRight);
                    l->setContentsMargins(8, 4, 8, 4);
                }
            }
            m_dualSplitter->insertWidget(0, m_leftTabWidget);
            m_dualSplitter->insertWidget(1, m_tbCenterOps);
            m_dualSplitter->insertWidget(2, m_rightTabWidget);
            if (m_tbCenterOps) {
                m_tbCenterOps->setVisible(!m_zenMode && m_actToggleCenterOps->isChecked() && m_isDualPane);
            }
        } else {
            m_dualSplitter->setOrientation(Qt::Horizontal);
            if (m_tbCenterOps) {
                m_tbCenterOps->setFixedWidth(38);
                m_tbCenterOps->setFixedHeight(QWIDGETSIZE_MAX);
                if (m_tbCenterOpsSeparator) {
                    m_tbCenterOpsSeparator->setFrameShape(QFrame::HLine);
                    m_tbCenterOpsSeparator->setStyleSheet("background-color: #45475a; max-height: 1px; max-width: 30px;");
                }
                if (QBoxLayout* l = qobject_cast<QBoxLayout*>(m_tbCenterOps->layout())) {
                    l->setDirection(QBoxLayout::TopToBottom);
                    l->setContentsMargins(4, 8, 4, 8);
                }
            }
            m_dualSplitter->insertWidget(0, m_leftTabWidget);
            m_dualSplitter->insertWidget(1, m_tbCenterOps);
            m_dualSplitter->insertWidget(2, m_rightTabWidget);
            if (m_tbCenterOps) {
                m_tbCenterOps->setVisible(!m_zenMode && m_actToggleCenterOps->isChecked() && m_isDualPane);
            }
        }
    }
}

void MainWindow::onToggleCasingOverlays(bool checked) {
    if (!m_isApplyingFolderProfile) {
        QSettings settings("Amifiles", "Amifiles");
        settings.setValue("preferences/casing_overlays", checked);
        QString targetRuleName = "default";
        if (m_hasActiveFolderRule) {
            targetRuleName = m_activeFolderRule.name;
        }
        for (auto& r : m_folderRules) {
            if (r.name.compare(targetRuleName, Qt::CaseInsensitive) == 0) {
                r.casingOverlaysActive = checked;
                m_activeFolderRule.casingOverlaysActive = checked;
                saveFolderRules();
                break;
            }
        }
    }
    for (int i = 0; i < m_leftTabWidget->count(); ++i) {
        FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
        if (p) p->refresh();
    }
    for (int i = 0; i < m_rightTabWidget->count(); ++i) {
        FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
        if (p) p->refresh();
    }
}

void MainWindow::onToggleAudioCoverArt(bool checked) {
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("preview/show_audio_cover_art", checked);
    settings.setValue("filepanel/show_audio_cover_art_icons", checked);
    if (m_previewPanel) {
        m_previewPanel->setAudioCoverArtVisible(checked);
    }
    if (leftPanel()) leftPanel()->refresh();
    if (rightPanel()) rightPanel()->refresh();
}

void MainWindow::onToggleSpectrum(bool checked) {
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("preview/show_spectrum_visualizer", checked);
    if (m_actToggleSpectrum && m_actToggleSpectrum->isChecked() != checked) {
        m_actToggleSpectrum->setChecked(checked);
    }
    if (m_previewPanel) {
        m_previewPanel->setSpectrumVisualizerVisible(checked);
    }
}

void MainWindow::onToggleLeftFilterText(bool checked) {
    for (int i = 0; i < m_leftTabWidget->count(); ++i) {
        FilePanel* panel = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
        if (panel) {
            panel->setFilterTextBarVisible(checked);
        }
    }
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("left_panel/filter_text_visible", checked);
}

void MainWindow::onToggleLeftCategoryButtons(bool checked) {
    for (int i = 0; i < m_leftTabWidget->count(); ++i) {
        FilePanel* panel = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
        if (panel) {
            panel->setCategoryButtonsVisible(checked);
        }
    }
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("left_panel/category_buttons_visible", checked);
}

void MainWindow::onToggleRightFilterText(bool checked) {
    for (int i = 0; i < m_rightTabWidget->count(); ++i) {
        FilePanel* panel = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
        if (panel) {
            panel->setFilterTextBarVisible(checked);
        }
    }
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("right_panel/filter_text_visible", checked);
}

void MainWindow::onToggleRightCategoryButtons(bool checked) {
    for (int i = 0; i < m_rightTabWidget->count(); ++i) {
        FilePanel* panel = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
        if (panel) {
            panel->setCategoryButtonsVisible(checked);
        }
    }
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("right_panel/category_buttons_visible", checked);
}

void MainWindow::onToggleConsole(bool checked) {
    if (m_bottomTabWidget) {
        m_bottomTabWidget->setVisible(!m_zenMode && checked);
    }
    if (!m_isApplyingFolderProfile) {
        QSettings settings("Amifiles", "Amifiles");
        settings.setValue("console/visible", checked);
        updateActiveRuleLayoutSetting("consoleVisible", checked);
    }
}

void MainWindow::onToggleFlatView(bool checked) {
    if (m_activePanel) {
        m_activePanel->setFlatViewEnabled(checked);
    }
}

void MainWindow::onToggleShowHiddenFiles(bool checked) {
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("preferences/show_hidden_files", checked);

    if (m_actShowHiddenFiles && m_actShowHiddenFiles->isChecked() != checked) {
        m_actShowHiddenFiles->setChecked(checked);
    }

    // Refresh all panels
    for (int i = 0; i < m_leftTabWidget->count(); ++i) {
        FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
        if (p) p->refresh();
    }
    for (int i = 0; i < m_rightTabWidget->count(); ++i) {
        FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
        if (p) p->refresh();
    }
}

#include "folderdiffdialog.h"

void MainWindow::onCompareSyncAction() {
    FilePanel* lp = leftPanel();
    FilePanel* rp = rightPanel();
    if (!lp || !rp) return;

    QString leftPath = lp->currentPath();
    QString rightPath = rp->currentPath();

    FolderDiffDialog dlg(leftPath, rightPath, this);
    dlg.exec();

    lp->refresh();
    rp->refresh();
}

void MainWindow::onDuplicateFinderAction() {
    if (!m_activePanel) return;

    QString scanPath = m_activePanel->currentPath();
    DuplicateFinderDialog dlg(scanPath, this);
    dlg.exec();

    m_activePanel->refresh();
}

// ================= Custom Script Buttons Implementation =================

void MainWindow::loadCustomButtons() {
    QSettings settings("Amifiles", "Amifiles");
    m_customButtons.clear();

    if (settings.contains("custom_toolbars_v1")) {
        syncCustomButtonsFromJson();
    } else {
        int count = settings.value("custom_buttons/count", -1).toInt();
        if (count == -1) {
            // First run: setup sample commands with standard Qt icons to demonstrate features
            m_customButtons.append(CustomButton{"Say Hello", "zenity --info --text=\"Hello from Amifiles!\\nActive Folder: $AMIFILES_CURRENT_DIR\"", "qt:SP_MessageBoxInformation"});
            m_customButtons.append(CustomButton{"Disk Space", "df -h | zenity --text-info --title=\"Disk Usage Summary\" --width=600 --height=400", "qt:SP_DriveHDIcon"});
            m_customButtons.append(CustomButton{"Count Files", "find . -maxdepth 1 -type f | wc -l | xargs -I {} zenity --info --text=\"There are {} files in the current folder.\"", "qt:SP_FileDialogContentsView"});
            saveCustomButtons();
        } else {
            for (int i = 0; i < count; ++i) {
                QString name = settings.value(QString("custom_buttons/btn_%1/name").arg(i)).toString();
                QString script = settings.value(QString("custom_buttons/btn_%1/script").arg(i)).toString();
                QString icon = settings.value(QString("custom_buttons/btn_%1/icon").arg(i)).toString();
                m_customButtons.append(CustomButton{name, script, icon});
            }
        }
    }
}

void MainWindow::syncCustomButtonsFromJson() {
    QSettings settings("Amifiles", "Amifiles");
    QString jsonStr = settings.value("custom_toolbars_v1").toString();
    QJsonArray arr;
    if (jsonStr.isEmpty()) {
        arr = ToolbarEditorDialog::getDefaultToolbarsJson();
    } else {
        arr = QJsonDocument::fromJson(jsonStr.toUtf8()).array();
    }

    m_customButtons.clear();
    for (int i = 0; i < arr.size(); ++i) {
        QJsonObject tbObj = arr[i].toObject();
        if (tbObj["id"].toString() == "customToolBar") {
            QJsonArray items = tbObj["items"].toArray();
            for (int j = 0; j < items.size(); ++j) {
                QJsonObject item = items[j].toObject();
                QString type = item["type"].toString();
                QString name = item["name"].toString();
                QString icon = item["icon"].toString();
                QString script;
                if (type == "custom") {
                    script = item["command"].toString();
                } else if (type == "internal") {
                    script = "@internal:" + item["id"].toString();
                } else if (type == "separator") {
                    continue;
                }
                m_customButtons.append(CustomButton{name, script, icon});
            }
            break;
        }
    }

    // Write back to legacy config
    settings.remove("custom_buttons");
    settings.setValue("custom_buttons/count", m_customButtons.size());
    for (int i = 0; i < m_customButtons.size(); ++i) {
        settings.setValue(QString("custom_buttons/btn_%1/name").arg(i), m_customButtons[i].name);
        settings.setValue(QString("custom_buttons/btn_%1/script").arg(i), m_customButtons[i].script);
        settings.setValue(QString("custom_buttons/btn_%1/icon").arg(i), m_customButtons[i].icon);
    }
}

void MainWindow::saveCustomButtons() {
    QSettings settings("Amifiles", "Amifiles");
    settings.remove("custom_buttons");
    settings.setValue("custom_buttons/count", m_customButtons.size());
    for (int i = 0; i < m_customButtons.size(); ++i) {
        settings.setValue(QString("custom_buttons/btn_%1/name").arg(i), m_customButtons[i].name);
        settings.setValue(QString("custom_buttons/btn_%1/script").arg(i), m_customButtons[i].script);
        settings.setValue(QString("custom_buttons/btn_%1/icon").arg(i), m_customButtons[i].icon);
    }

    // Sync into custom_toolbars_v1
    QString jsonStr = settings.value("custom_toolbars_v1").toString();
    QJsonArray arr;
    if (jsonStr.isEmpty()) {
        arr = ToolbarEditorDialog::getDefaultToolbarsJson();
    } else {
        arr = QJsonDocument::fromJson(jsonStr.toUtf8()).array();
    }

    for (int i = 0; i < arr.size(); ++i) {
        QJsonObject tbObj = arr[i].toObject();
        if (tbObj["id"].toString() == "customToolBar") {
            QJsonArray items;
            for (const auto& btn : m_customButtons) {
                QJsonObject item;
                if (btn.script.startsWith("@internal:")) {
                    item["type"] = "internal";
                    item["id"] = btn.script.mid(10);
                } else {
                    item["type"] = "custom";
                    item["command"] = btn.script;
                }
                item["name"] = btn.name;
                item["icon"] = btn.icon;
                items.append(item);
            }
            tbObj["items"] = items;
            arr[i] = tbObj;
            break;
        }
    }
    settings.setValue("custom_toolbars_v1", QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void MainWindow::rebuildCustomToolBar() {
    if (!m_customToolBar) return;
    m_customToolBar->clear();

    // Populate buttons loaded from settings
    for (int i = 0; i < m_customButtons.size(); ++i) {
        if (!m_activeToolbarFilter.isEmpty() && !m_activeToolbarFilter.contains(m_customButtons[i].name)) {
            continue;
        }
        QIcon qicon;
        QString iconPath = m_customButtons[i].icon;
        if (!iconPath.isEmpty()) {
            if (iconPath.startsWith("theme:")) {
                qicon = QIcon::fromTheme(iconPath.mid(6));
            } else if (iconPath.startsWith("qt:")) {
                QString qtKey = iconPath.mid(3);
                QStyle::StandardPixmap pixmap = QStyle::SP_CustomBase;
                if (qtKey == "SP_MessageBoxInformation") pixmap = QStyle::SP_MessageBoxInformation;
                else if (qtKey == "SP_DriveHDIcon") pixmap = QStyle::SP_DriveHDIcon;
                else if (qtKey == "SP_FileDialogContentsView") pixmap = QStyle::SP_FileDialogContentsView;
                
                if (pixmap != QStyle::SP_CustomBase) {
                    qicon = style()->standardIcon(pixmap);
                }
            } else {
                qicon = QIcon(iconPath);
            }
        }

        QAction* act = m_customToolBar->addAction(qicon, m_customButtons[i].name);
        act->setProperty("script", m_customButtons[i].script);
        act->setProperty("icon", m_customButtons[i].icon);
        act->setProperty("index", i);
        act->setProperty("isCustom", true);
        connect(act, &QAction::triggered, this, &MainWindow::onCustomButtonClicked);
    }

    // Install event filter on all children buttons to capture right-clicks for the Home context menu
    for (QToolButton* btn : m_customToolBar->findChildren<QToolButton*>()) {
        btn->installEventFilter(this);
    }
}

void MainWindow::onAddCustomButton() {
    CustomButtonDialog dlg("", "", "", this);
    if (dlg.exec() == QDialog::Accepted) {
        QString name = dlg.buttonName();
        QString script = dlg.script();
        QString icon = dlg.iconPath();
        if (name.isEmpty() || script.isEmpty()) return;

        m_customButtons.append(CustomButton{name, script, icon});
        saveCustomButtons();
        rebuildCustomToolBar();
        statusBar()->showMessage(QString("Custom button '%1' added.").arg(name), 3000);
    }
}

void MainWindow::onCustomButtonClicked() {
    QAction* act = qobject_cast<QAction*>(sender());
    if (!act || !m_activePanel) return;

    QString script = act->property("script").toString().trimmed();
    if (script.isEmpty()) return;

    auto isInternalCmd = [](const QString& s) {
        return s.startsWith("@internal:") || s.startsWith("app.") ||
               s.startsWith("Toggle") || s.startsWith("Save") ||
               s.startsWith("Load") || s.startsWith("Manage");
    };
    if (isInternalCmd(script)) {
        executeInternalCommand(script);
        return;
    }

    const QString actText = act->text();
    QProcess* process = new QProcess(this);
    process->setWorkingDirectory(m_activePanel->currentPath());

    // Inject active directories and file selection to script env
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("AMIFILES_CURRENT_DIR", m_activePanel->currentPath());
    
    QStringList selected = m_activePanel->selectedPaths();
    if (!selected.isEmpty()) {
        env.insert("AMIFILES_SELECTED_FIRST", selected.first());
        env.insert("AMIFILES_SELECTED", selected.join("\n"));
    }
    process->setProcessEnvironment(env);

    statusBar()->showMessage(QString("Executing '%1'...").arg(actText), 3000);

    if (m_consolePanel) {
        m_consolePanel->appendSystem(QString("=== Running Command: %1 ===").arg(actText));
        m_consolePanel->appendSystem(QString("Working Directory: %1").arg(m_activePanel->currentPath()));
    }

    connect(process, &QProcess::readyReadStandardOutput, this, [this, process]() {
        if (m_consolePanel) {
            m_consolePanel->appendOutput(QString::fromUtf8(process->readAllStandardOutput()));
        }
    });

    connect(process, &QProcess::readyReadStandardError, this, [this, process]() {
        if (m_consolePanel) {
            m_consolePanel->appendError(QString::fromUtf8(process->readAllStandardError()));
        }
    });

    auto shellQuote = [](QString val) {
        val.replace('\'', "'\\''");
        return "'" + val + "'";
    };

    QString commandStr = script;
    QString activeDir = m_activePanel ? m_activePanel->currentPath() : "";
    FilePanel* destPanel = (m_activePanel == leftPanel()) ? rightPanel() : leftPanel();
    QString destDir = destPanel ? destPanel->currentPath() : "";
    QString firstSelected = selected.isEmpty() ? "" : selected.first();

    commandStr.replace("\"{filepath}\"", shellQuote(firstSelected));
    commandStr.replace("{filepath}", shellQuote(firstSelected));
    commandStr.replace("\"{dir}\"", shellQuote(activeDir));
    commandStr.replace("{dir}", shellQuote(activeDir));
    commandStr.replace("\"{dest}\"", shellQuote(destDir));
    commandStr.replace("{dest}", shellQuote(destDir));

    connect(process, &QProcess::errorOccurred, this, [this, process, actText](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            statusBar()->showMessage(QString("Command '%1' failed to start!").arg(actText), 4000);
            if (m_consolePanel) m_consolePanel->appendError("Command failed to start.");
            process->deleteLater();
        }
    });

    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, process, actText](int exitCode, QProcess::ExitStatus status) {
        if (status == QProcess::CrashExit) {
            statusBar()->showMessage(QString("Command '%1' crashed!").arg(actText), 4000);
            if (m_consolePanel) m_consolePanel->appendError("Command crashed!");
        } else if (exitCode != 0) {
            statusBar()->showMessage(QString("Command '%1' returned exit code %2").arg(actText).arg(exitCode), 4000);
            if (m_consolePanel) m_consolePanel->appendError(QString("Command finished with exit code: %1").arg(exitCode));
        } else {
            statusBar()->showMessage(QString("Command '%1' completed successfully.").arg(actText), 3000);
            if (m_consolePanel) m_consolePanel->appendSystem("Command finished successfully.");
            if (leftPanel()) leftPanel()->refresh();
            if (rightPanel()) rightPanel()->refresh();
        }
        process->deleteLater();
    });

    // Execute in bash shell environment
    process->start("bash", {"-c", commandStr});
}

void MainWindow::onCustomToolBarContextMenu(const QPoint& pos) {
    Q_UNUSED(pos);
    // Context menu is disabled when Edit Mode is OFF
}

void MainWindow::onSaveSearchPreset() {
    if (!m_activePanel) return;
    
    QString query = m_activePanel->searchQuery();
    if (query.isEmpty()) {
        QMessageBox::information(this, "Save Search Preset", "Please enter a search query in the search bar first.");
        return;
    }
    
    bool ok;
    QString presetName = QInputDialog::getText(this, "Save Search Preset", 
                                               "Enter a name for this search preset:", 
                                               QLineEdit::Normal, "", &ok);
    if (!ok || presetName.trimmed().isEmpty()) {
        return;
    }
    
    QSettings settings("Amifiles", "Amifiles");
    QVariantList presets = settings.value("search/presets").toList();
    
    QVariantMap newPreset;
    newPreset["name"] = presetName.trimmed();
    newPreset["query"] = query;
    presets.append(newPreset);
    
    settings.setValue("search/presets", presets);
    statusBar()->showMessage(QString("Search preset '%1' saved.").arg(presetName), 3000);
}

void MainWindow::updateSearchPresetsMenu() {
    m_menuSearchPresets->clear();
    
    QSettings settings("Amifiles", "Amifiles");
    QVariantList presets = settings.value("search/presets").toList();
    
    if (presets.isEmpty()) {
        QAction* emptyAct = m_menuSearchPresets->addAction("No presets saved");
        emptyAct->setEnabled(false);
        return;
    }
    
    for (const QVariant& pVar : presets) {
        QVariantMap pMap = pVar.toMap();
        QString name = pMap["name"].toString();
        QString query = pMap["query"].toString();
        
        QAction* act = m_menuSearchPresets->addAction(QString("%1 (%2)").arg(name, query));
        act->setData(query);
        connect(act, &QAction::triggered, this, &MainWindow::onSearchPresetTriggered);
    }
}

void MainWindow::onSearchPresetTriggered() {
    QAction* act = qobject_cast<QAction*>(sender());
    if (!act) return;
    
    QString query = act->data().toString();
    if (m_activePanel) {
        m_activePanel->setSearchQuery(query);
    }
}

MainWindow::~MainWindow() {
    if (m_previewPanel) {
        disconnect(m_previewPanel, nullptr, nullptr, nullptr);
        if (m_previewPanel->player()) {
            disconnect(m_previewPanel->player(), nullptr, nullptr, nullptr);
        }
    }
    if (m_themePlayer) {
        m_themePlayer->stop();
        delete m_themePlayer;
    }
    if (m_themeAudioOutput) {
        delete m_themeAudioOutput;
    }
}

FilePanel* MainWindow::leftPanel() const {
    if (!m_leftTabWidget) return nullptr;
    return qobject_cast<FilePanel*>(m_leftTabWidget->currentWidget());
}

FilePanel* MainWindow::rightPanel() const {
    if (!m_rightTabWidget) return nullptr;
    return qobject_cast<FilePanel*>(m_rightTabWidget->currentWidget());
}

FilePanel* MainWindow::createTab(QTabWidget* tabWidget, const QString& path) {
    FilePanel* panel = new FilePanel(path, tabWidget);

    connect(panel, &FilePanel::panelActivated, this, &MainWindow::onPanelActivated);
    connect(panel, &FilePanel::fileSelected, this, &MainWindow::onFileSelected);
    connect(panel, &FilePanel::zenModeToggled, this, &MainWindow::setZenMode);
    connect(panel, &FilePanel::playMediaBuiltinRequested, this, &MainWindow::onPlayMediaBuiltin);
    connect(panel, &FilePanel::playMediaFullscreenRequested, this, &MainWindow::onPlayMediaFullscreen);
    connect(panel, &FilePanel::playQueueFullscreenRequested, this, &MainWindow::onPlayQueueFullscreen);
    connect(panel, &FilePanel::queueMediaBuiltinRequested, this, &MainWindow::onQueueMediaBuiltin);
    connect(panel, &FilePanel::viewModeChanged, this, &MainWindow::onActivePanelViewModeChanged);
    connect(panel, &FilePanel::folderArtDetected, this, &MainWindow::onFolderArtDetected);
    connect(panel, &FilePanel::pathChanged, this, &MainWindow::onPathChanged);
    connect(panel, &FilePanel::clonePathRequested, this, &MainWindow::onClonePathRequested);
    connect(panel, &FilePanel::tabPressed, this, &MainWindow::onTabPressed);
    connect(panel, &FilePanel::viewModeChanged, this, &MainWindow::updateScrollSyncConnections);
    connect(panel, &FilePanel::openNewTabRequested, this, [this, tabWidget](const QString& targetPath) {
        createTab(tabWidget, targetPath);
    });
    connect(panel, &FilePanel::playlistPlayRequested, this, [this](const QStringList& paths) {
        if (m_previewPanel) m_previewPanel->playPlaylist(paths);
    });
    connect(panel, &FilePanel::playPauseRequested, this, [this, panel]() {
        if (m_previewPanel && m_previewPanel->player()) {
            QMediaPlayer* p = m_previewPanel->player();
            if (m_previewPanel->playlist().isEmpty()) {
                QStringList plist = panel->getTrackListPaths();
                if (!plist.isEmpty()) {
                    m_previewPanel->playPlaylist(plist);
                    int idx = panel->getTrackListCurrentIndex();
                    if (idx < 0) idx = 0;
                    m_previewPanel->playPlaylistIndex(idx);
                }
            } else {
                if (p->playbackState() == QMediaPlayer::PlayingState) {
                    p->pause();
                } else {
                    p->play();
                }
            }
        }
    });
    connect(panel, &FilePanel::prevTrackRequested, this, [this, panel]() {
        if (m_previewPanel) {
            if (m_previewPanel->playlist().isEmpty()) {
                QStringList plist = panel->getTrackListPaths();
                if (!plist.isEmpty()) {
                    m_previewPanel->playPlaylist(plist);
                    int idx = panel->getTrackListCurrentIndex();
                    if (idx < 0) idx = 0;
                    m_previewPanel->playPlaylistIndex(idx);
                }
            }
            m_previewPanel->onPrevTrack();
        }
    });
    connect(panel, &FilePanel::nextTrackRequested, this, [this, panel]() {
        if (m_previewPanel) {
            if (m_previewPanel->playlist().isEmpty()) {
                QStringList plist = panel->getTrackListPaths();
                if (!plist.isEmpty()) {
                    m_previewPanel->playPlaylist(plist);
                    int idx = panel->getTrackListCurrentIndex();
                    if (idx < 0) idx = 0;
                    m_previewPanel->playPlaylistIndex(idx);
                }
            }
            m_previewPanel->onNextTrack();
        }
    });
    connect(panel, &FilePanel::shuffleToggledRequested, this, [this]() {
        if (m_previewPanel) {
            m_previewPanel->onShuffleToggled();
        }
    });
    connect(panel, &FilePanel::repeatClickedRequested, this, [this]() {
        if (m_previewPanel) {
            m_previewPanel->onRepeatClicked();
        }
    });
    connect(panel, &FilePanel::volumeChangedRequested, this, [this](int value) {
        if (m_previewPanel) {
            m_previewPanel->setVolume(value);
        }
    });
    connect(panel, &FilePanel::saveDefaultProfileRequested, this, &MainWindow::onSaveDefaultProfile);
    connect(panel, &FilePanel::loadDefaultProfileRequested, this, &MainWindow::onLoadDefaultProfile);
    connect(panel, &FilePanel::saveFolderProfileRequested, this, &MainWindow::onSaveFolderProfileForCurrentDir);
    connect(panel, &FilePanel::configureFolderLayoutsRequested, this, &MainWindow::onConfigureFolderLayouts);

    connect(panel, &FilePanel::fileSelected, this, [this, panel](const QString& path) {
        if (m_inspectorDock && m_inspectorDock->isVisible() && m_inspectorSidebar && panel == m_activePanel) {
            m_inspectorSidebar->inspectFile(path);
        }
    });

    if (m_previewPanel && m_previewPanel->player()) {
        panel->onPlaybackStateChanged(static_cast<int>(m_previewPanel->player()->playbackState()));
        
        connect(m_previewPanel->player(), &QMediaPlayer::positionChanged, panel, [panel](qint64 pos) {
            QWidget* mw = panel->parentWidget();
            while (mw && !mw->inherits("MainWindow")) mw = mw->parentWidget();
            MainWindow* mainWin = qobject_cast<MainWindow*>(mw);
            if (mainWin && mainWin->previewPanel() && mainWin->previewPanel()->player()) {
                panel->updatePlaybackProgress(pos, mainWin->previewPanel()->player()->duration());
            }
        });
        connect(m_previewPanel->player(), &QMediaPlayer::durationChanged, panel, [panel](qint64 dur) {
            QWidget* mw = panel->parentWidget();
            while (mw && !mw->inherits("MainWindow")) mw = mw->parentWidget();
            MainWindow* mainWin = qobject_cast<MainWindow*>(mw);
            if (mainWin && mainWin->previewPanel() && mainWin->previewPanel()->player()) {
                panel->updatePlaybackProgress(mainWin->previewPanel()->player()->position(), dur);
            }
        });
    }

    panel->proxyModel()->setAgeColoringEnabled(m_ageColoringEnabled);

    bool isLeft = (tabWidget == m_leftTabWidget);
    if (isLeft) {
        if (m_actLeftShowFilterText) panel->setFilterTextBarVisible(m_actLeftShowFilterText->isChecked());
        if (m_actLeftShowCategoryButtons) panel->setCategoryButtonsVisible(m_actLeftShowCategoryButtons->isChecked());
    } else {
        if (m_actRightShowFilterText) panel->setFilterTextBarVisible(m_actRightShowFilterText->isChecked());
        if (m_actRightShowCategoryButtons) panel->setCategoryButtonsVisible(m_actRightShowCategoryButtons->isChecked());
    }

    // Keep tab title sync'd with path changes
    connect(panel, &FilePanel::pathChanged, this, [tabWidget, panel](const QString& newPath) {
        int idx = tabWidget->indexOf(panel);
        if (idx != -1) {
            QString name = QFileInfo(newPath).fileName();
            if (name.isEmpty()) name = newPath;
            if (panel->isPinned()) name = "📌 " + name;
            if (panel->isPathLocked()) name += " 🔒";
            else if (panel->isPathLockedWithSubdirs()) name += " 📂🔒";
            tabWidget->setTabText(idx, name);
        }
    });

    QString name = QFileInfo(path).fileName();
    if (name.isEmpty()) name = path;

    int index = tabWidget->addTab(panel, name);
    tabWidget->setCurrentIndex(index);

    updateSiblingLinks();
    return panel;
}

void MainWindow::updateSiblingLinks() {
    FilePanel* left = leftPanel();
    FilePanel* right = rightPanel();
    if (left && right) {
        left->setSiblingPanel(right);
        right->setSiblingPanel(left);
    }
    updateScrollSyncConnections();
}

void MainWindow::onLeftTabChanged(int index) {
    Q_UNUSED(index);
    updateSiblingLinks();
    FilePanel* lp = leftPanel();
    if (lp) {
        onPanelActivated(lp);
        QStringList selected = lp->selectedPaths();
        if (!selected.isEmpty()) {
            onFileSelected(selected.first());
        }
    }
}

void MainWindow::onRightTabChanged(int index) {
    Q_UNUSED(index);
    updateSiblingLinks();
    FilePanel* rp = rightPanel();
    if (rp) {
        onPanelActivated(rp);
        QStringList selected = rp->selectedPaths();
        if (!selected.isEmpty()) {
            onFileSelected(selected.first());
        }
    }
}

void MainWindow::onTabCloseRequested(int index) {
    QTabWidget* tabWidget = qobject_cast<QTabWidget*>(sender());
    if (!tabWidget) {
        if (m_activePanel) {
            if (m_leftTabWidget->indexOf(m_activePanel) != -1) {
                tabWidget = m_leftTabWidget;
            } else if (m_rightTabWidget->indexOf(m_activePanel) != -1) {
                tabWidget = m_rightTabWidget;
            }
        }
    }
    if (!tabWidget) return;

    if (tabWidget->count() <= 1) {
        statusBar()->showMessage("Cannot close the last tab.", 3000);
        return;
    }

    QWidget* widget = tabWidget->widget(index);
    FilePanel* panel = qobject_cast<FilePanel*>(widget);
    if (panel && panel->isPinned()) {
        QMessageBox::warning(this, "Pinned Tab", "This tab is pinned and cannot be closed.");
        return;
    }
    tabWidget->removeTab(index);
    widget->deleteLater();

    updateSiblingLinks();
    
    FilePanel* active = qobject_cast<FilePanel*>(tabWidget->currentWidget());
    if (active) {
        onPanelActivated(active);
    }
}

void MainWindow::onNewTabAction() {
    QTabWidget* activeTabWidget = nullptr;
    FilePanel* active = m_activePanel;
    if (active) {
        if (m_leftTabWidget->indexOf(active) != -1) {
            activeTabWidget = m_leftTabWidget;
        } else if (m_rightTabWidget->indexOf(active) != -1) {
            activeTabWidget = m_rightTabWidget;
        }
    }

    if (!activeTabWidget) {
        activeTabWidget = m_leftTabWidget;
    }

    QString currentPath = QDir::homePath();
    FilePanel* currentPanel = qobject_cast<FilePanel*>(activeTabWidget->currentWidget());
    if (currentPanel) {
        currentPath = currentPanel->currentPath();
    }

    createTab(activeTabWidget, currentPath);
    statusBar()->showMessage("New tab opened.", 2000);
}

void MainWindow::onCloseTabAction() {
    QTabWidget* activeTabWidget = nullptr;
    FilePanel* active = m_activePanel;
    if (active) {
        if (m_leftTabWidget->indexOf(active) != -1) {
            activeTabWidget = m_leftTabWidget;
        } else if (m_rightTabWidget->indexOf(active) != -1) {
            activeTabWidget = m_rightTabWidget;
        }
    }

    if (!activeTabWidget) return;

    int idx = activeTabWidget->currentIndex();
    if (idx != -1) {
        onTabCloseRequested(idx);
    }
}

void MainWindow::onShowHelpAction() {
    HelpDialog dlg(this);
    dlg.exec();
}

void MainWindow::onSpaceAnalyzerAction() {
    if (!m_activePanel) return;

    QString startPath = m_activePanel->currentPath();
    SpaceAnalyzerDialog dlg(startPath, this);
    if (dlg.exec() == QDialog::Accepted) {
        if (dlg.navigateRequested() && !dlg.selectedPath().isEmpty()) {
            m_activePanel->setPath(dlg.selectedPath());
        }
    }
}

void MainWindow::onToggleFavoritesSidebar(bool checked) {
    if (m_sidebarTabWidget) {
        m_sidebarTabWidget->setVisible(!m_zenMode && checked);
        if (!m_isApplyingFolderProfile) {
            QSettings settings("Amifiles", "Amifiles");
            settings.setValue("favorites/sidebar_visible", checked);
            updateActiveRuleLayoutSetting("favoritesSidebarVisible", checked);
        }
        queueAdjustSplitterSizes();
    }
}

void MainWindow::onFavoritesSidebarClicked(QListWidgetItem* item) {
    if (!item) return;
    QString path = item->data(Qt::UserRole).toString();
    if (path.isEmpty()) return;

    if (m_activePanel) {
        m_activePanel->setPath(path);
    }
}

void MainWindow::refreshRecentsSidebar() {
    if (!m_recentsSidebar) return;
    m_recentsSidebar->clear();

    QSettings settings("Amifiles", "Amifiles");
    QStringList recents = settings.value("recents/folders").toStringList();
    for (const QString& path : recents) {
        QFileInfo info(path);
        QString folderName = info.fileName();
        if (folderName.isEmpty()) {
            folderName = path;
        }

        QListWidgetItem* item = new QListWidgetItem();
        item->setText(folderName);
        item->setToolTip(path);
        item->setData(Qt::UserRole, path);
        item->setIcon(QApplication::style()->standardIcon(QStyle::SP_DirIcon));
        m_recentsSidebar->addItem(item);
    }
}

void MainWindow::addToRecentFolders(const QString& path) {
    if (path.isEmpty()) return;
    
    if (path.startsWith("search://") || path.startsWith("archive://") || path.startsWith("smart://")) {
        return;
    }
    
    QDir dir(path);
    if (!dir.exists()) return;
    
    QString cleanPath = QDir::cleanPath(path);
    
    QSettings settings("Amifiles", "Amifiles");
    QStringList recents = settings.value("recents/folders").toStringList();
    
    recents.removeAll(cleanPath);
    recents.prepend(cleanPath);
    
    while (recents.size() > 15) {
        recents.removeLast();
    }
    
    settings.setValue("recents/folders", recents);
    refreshRecentsSidebar();
}

void MainWindow::refreshFavoritesSidebar() {
    if (!m_favoritesSidebar) return;
    m_favoritesSidebar->clear();

    QStringList favorites = FavoritesManager::instance().getFavorites();
    for (const QString& path : favorites) {
        QFileInfo info(path);
        QString folderName = info.fileName();
        if (folderName.isEmpty()) {
            folderName = path;
        }

        QListWidgetItem* item = new QListWidgetItem();
        item->setText(folderName);
        item->setToolTip(path);
        item->setData(Qt::UserRole, path);
        item->setIcon(QApplication::style()->standardIcon(QStyle::SP_DirIcon));
        m_favoritesSidebar->addItem(item);
    }

    QStringList dynamicPaths = FavoritesManager::instance().getEvaluatedDynamicPaths();
    if (!dynamicPaths.isEmpty()) {
        QListWidgetItem* separatorItem = new QListWidgetItem();
        separatorItem->setText("── Dynamic Bookmarks ──");
        separatorItem->setFlags(Qt::NoItemFlags);
        separatorItem->setTextAlignment(Qt::AlignCenter);
        separatorItem->setForeground(QBrush(QColor("#f5c2e7")));
        m_favoritesSidebar->addItem(separatorItem);

        for (const QString& path : dynamicPaths) {
            QFileInfo info(path);
            QString folderName = info.fileName();
            if (folderName.isEmpty()) {
                folderName = path;
            }

            QListWidgetItem* item = new QListWidgetItem();
            item->setText(folderName);
            item->setToolTip(path);
            item->setData(Qt::UserRole, path);
            item->setIcon(QApplication::style()->standardIcon(QStyle::SP_FileDialogListView));
            m_favoritesSidebar->addItem(item);
        }
    }

    QList<DynamicFavoriteRule> smartRules = FavoritesManager::instance().getDynamicRules();
    if (!smartRules.isEmpty()) {
        QListWidgetItem* separatorItem = new QListWidgetItem();
        separatorItem->setText("── Smart Virtual Folders ──");
        separatorItem->setFlags(Qt::NoItemFlags);
        separatorItem->setTextAlignment(Qt::AlignCenter);
        separatorItem->setForeground(QBrush(QColor("#a6e3a1"))); // light green
        m_favoritesSidebar->addItem(separatorItem);

        for (const auto& rule : smartRules) {
            QListWidgetItem* item = new QListWidgetItem();
            item->setText(rule.name);
            item->setToolTip(QString("Smart dynamic query: %1 (%2)").arg(rule.ruleType).arg(rule.value));
            item->setData(Qt::UserRole, "smart://" + rule.name);
            item->setIcon(QApplication::style()->standardIcon(QStyle::SP_FileDialogContentsView));
            m_favoritesSidebar->addItem(item);
        }
    }
}

void MainWindow::onQuickFilterSidebarClicked(QListWidgetItem* item) {
    if (!item) return;
    if (!m_activePanel || !m_activePanel->proxyModel()) return;

    QString text = item->text();
    FileFilterProxyModel* model = m_activePanel->proxyModel();

    if (text == "Show All Files") {
        model->clearAdvancedFilters();
    } else if (text == "Large Files (> 100 MB)") {
        model->setSizeFilter(100ULL * 1024 * 1024, -1);
    } else if (text == "Medium Files (1 - 100 MB)") {
        model->setSizeFilter(1024 * 1024, 100ULL * 1024 * 1024);
    } else if (text == "Small Files (< 1 MB)") {
        model->setSizeFilter(0, 1024 * 1024 - 1);
    } else if (text == "Modified Today") {
        QDateTime todayStart(QDate::currentDate(), QTime(0, 0, 0));
        model->setDateFilter(todayStart, QDateTime());
    } else if (text == "Modified This Week") {
        QDateTime weekStart(QDate::currentDate().addDays(-7), QTime(0, 0, 0));
        model->setDateFilter(weekStart, QDateTime());
    } else if (text == "Modified This Month") {
        QDateTime monthStart(QDate::currentDate().addMonths(-1), QTime(0, 0, 0));
        model->setDateFilter(monthStart, QDateTime());
    }
}

void MainWindow::registerKeybindableAction(const QString& id, QAction* action) {
    if (action) {
        m_keybindableActions[id] = action;
    }
}

void MainWindow::loadKeybindings() {
    // Initialize default keybindings mapping
    m_keybindings["copy"] = QKeySequence::Copy;
    m_keybindings["cut"] = QKeySequence::Cut;
    m_keybindings["paste"] = QKeySequence::Paste;
    m_keybindings["delete"] = QKeySequence::Delete;
    m_keybindings["rename"] = QKeySequence(Qt::Key_F2);
    m_keybindings["new_folder"] = QKeySequence("Ctrl+N");
    m_keybindings["properties"] = QKeySequence("Alt+Return");
    m_keybindings["refresh"] = QKeySequence(Qt::Key_F5);
    m_keybindings["toggle_dual_pane"] = QKeySequence("Ctrl+D");
    m_keybindings["toggle_preview"] = QKeySequence("Ctrl+P");
    m_keybindings["mute_preview"] = QKeySequence("Ctrl+M");
    m_keybindings["toggle_flat_view"] = QKeySequence("Ctrl+F");
    m_keybindings["compare_sync"] = QKeySequence("Ctrl+S");
    m_keybindings["space_analyzer"] = QKeySequence("Ctrl+K");
    m_keybindings["dup_finder"] = QKeySequence("Ctrl+J");
    m_keybindings["help"] = QKeySequence(Qt::Key_F1);
    m_keybindings["remote_mount"] = QKeySequence("Ctrl+R");
    m_keybindings["cloud_mount"] = QKeySequence("Ctrl+Shift+G");
    m_keybindings["batch_images"] = QKeySequence("Ctrl+I");
    m_keybindings["folder_image_renamer"] = QKeySequence("Ctrl+Alt+I");
    m_keybindings["process_manager"] = QKeySequence("Ctrl+Alt+P");
    m_keybindings["vault_encrypt"] = QKeySequence("Ctrl+Shift+E");
    m_keybindings["vault_decrypt"] = QKeySequence("Ctrl+Shift+D");
    m_keybindings["shred"] = QKeySequence("Shift+Delete");
    m_keybindings["checksum"] = QKeySequence("Ctrl+H");
    m_keybindings["configure_layouts"] = QKeySequence("Ctrl+Shift+L");
    m_keybindings["configure_age_styles"] = QKeySequence("Ctrl+Shift+A");
    m_keybindings["play_folder"] = QKeySequence("Ctrl+Alt+F");
    m_keybindings["queue_folder"] = QKeySequence("Ctrl+Alt+Q");
    m_keybindings["play_queue"] = QKeySequence("Ctrl+Alt+Space");
    m_keybindings["play_collection"] = QKeySequence("Ctrl+Space");
    m_keybindings["go_smart_home"] = QKeySequence("Alt+Home");

    QSettings settings("Amifiles", "Amifiles");
    settings.beginGroup("Keybindings");
    for (const QString& id : m_keybindings.keys()) {
        if (settings.contains(id)) {
            m_keybindings[id] = QKeySequence(settings.value(id).toString());
        }
    }
    settings.endGroup();

    // Prioritize/sync from remote control shortcuts (Page 6 of Preferences)
    if (settings.contains("shortcuts/play_folder")) {
        m_keybindings["play_folder"] = QKeySequence(settings.value("shortcuts/play_folder").toString());
    }
    if (settings.contains("shortcuts/queue_folder")) {
        m_keybindings["queue_folder"] = QKeySequence(settings.value("shortcuts/queue_folder").toString());
    }
    if (settings.contains("shortcuts/play_queue")) {
        m_keybindings["play_queue"] = QKeySequence(settings.value("shortcuts/play_queue").toString());
    }
    if (settings.contains("shortcuts/play_collection")) {
        m_keybindings["play_collection"] = QKeySequence(settings.value("shortcuts/play_collection").toString());
    }
    if (settings.contains("shortcuts/go_smart_home")) {
        m_keybindings["go_smart_home"] = QKeySequence(settings.value("shortcuts/go_smart_home").toString());
    }
}

void MainWindow::saveKeybindings() {
    QSettings settings("Amifiles", "Amifiles");
    settings.beginGroup("Keybindings");
    for (auto it = m_keybindings.begin(); it != m_keybindings.end(); ++it) {
        settings.setValue(it.key(), it.value().toString());
    }
    settings.endGroup();

    // Keep Page 6 remote control preferences in sync
    settings.setValue("shortcuts/play_folder", m_keybindings["play_folder"].toString());
    settings.setValue("shortcuts/queue_folder", m_keybindings["queue_folder"].toString());
    settings.setValue("shortcuts/play_queue", m_keybindings["play_queue"].toString());
    settings.setValue("shortcuts/play_collection", m_keybindings["play_collection"].toString());
    settings.setValue("shortcuts/go_smart_home", m_keybindings["go_smart_home"].toString());
}

void MainWindow::applyKeybindings() {
    for (auto it = m_keybindings.begin(); it != m_keybindings.end(); ++it) {
        QAction* act = m_keybindableActions.value(it.key());
        if (act) {
            act->setShortcut(it.value());
        }
    }
}

void MainWindow::onKeybindingsEditorAction() {
    KeybindingsEditorDialog dlg(m_keybindings, this);
    if (dlg.exec() == QDialog::Accepted) {
        m_keybindings = dlg.getNewBindings();
        saveKeybindings();
        applyKeybindings();
        statusBar()->showMessage("Keyboard shortcuts updated.", 3000);
    }
}

void MainWindow::onCalculateChecksum() {
    QString activePath;
    if (m_activePanel) {
        QStringList paths = m_activePanel->selectedPaths();
        if (!paths.isEmpty() && QFileInfo(paths.first()).isFile()) {
            activePath = paths.first();
        }
    }
    ChecksumDialog dlg(activePath, this);
    dlg.exec();
}

void MainWindow::onAdvancedSearch() {
    QString startPath = QDir::homePath();
    if (m_activePanel) {
        startPath = m_activePanel->currentPath();
    }
    SearchDialog dlg(startPath, this);
    dlg.exec();
}

void MainWindow::navigateToPathAndSelect(const QString& filePath) {
    if (m_activePanel) {
        m_activePanel->selectFilePath(filePath);
    }
}

static bool isPathLockedPersistent(const QString& path) {
    QString p = QDir::cleanPath(path);
    while (!p.isEmpty() && p != "/" && p != ".") {
        if (TagManager::instance().isFileLocked(p)) {
            return true;
        }
        QFileInfo info(p);
        QString parent = info.absolutePath();
        if (parent == p) break;
        p = parent;
    }
    return false;
}

void MainWindow::onSecureShred() {
    if (!m_activePanel) return;
    QStringList paths = m_activePanel->selectedPaths();
    if (paths.isEmpty()) {
        QMessageBox::information(this, "Secure Shredder", "Please select one or more files/folders in the file view panel first.");
        return;
    }

    // Check if any selected paths or nested files/directories are locked (read-only)
    bool containsLocked = false;
    QString lockedPath;
    for (const QString& path : paths) {
        if (!QFileInfo(path).isWritable() || isPathLockedPersistent(path)) {
            containsLocked = true;
            lockedPath = path;
            break;
        }
        if (QFileInfo(path).isDir()) {
            QDirIterator it(path, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                QString childPath = it.next();
                if (!QFileInfo(childPath).isWritable() || isPathLockedPersistent(childPath)) {
                    containsLocked = true;
                    lockedPath = childPath;
                    break;
                }
            }
        }
        if (containsLocked) break;
    }

    if (containsLocked) {
        QMessageBox::warning(this, "Shredder Blocked",
            QString("Cannot shred: One or more selected items (or their nested files/folders) are locked.\n\nLocked item found:\n%1\n\nPlease unlock it first.")
            .arg(lockedPath));
        return;
    }

    ShredDialog dlg(paths, this);
    if (dlg.exec() == QDialog::Accepted) {
        m_activePanel->refresh();
    }
}

void MainWindow::onRemoteMount() {
    RemoteMountDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        updateDrivesList();
        QString path = dlg.mountedPath();
        if (!path.isEmpty() && m_activePanel) {
            int retries = 0;
            while (!QDir(path).exists() && retries < 20) {
                QThread::msleep(100);
                retries++;
            }
            m_activePanel->setPath(path);
        }
    }
}

void MainWindow::onCloudMount() {
    CloudMountDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        updateDrivesList();
        QString path = dlg.mountedPath();
        if (!path.isEmpty() && m_activePanel) {
            int retries = 0;
            while (!QDir(path).exists() && retries < 20) {
                QThread::msleep(100);
                retries++;
            }
            m_activePanel->setPath(path);
        }
    }
}

class CreateVhdDialog : public QDialog {
public:
    explicit CreateVhdDialog(const QString& defaultDir, QWidget* parent = nullptr) : QDialog(parent) {
        setWindowTitle("Create Virtual Hard Disk (VHD)");
        resize(450, 220);

        QVBoxLayout* mainLayout = new QVBoxLayout(this);
        QFormLayout* formLayout = new QFormLayout();

        QHBoxLayout* pathLayout = new QHBoxLayout();
        m_txtPath = new QLineEdit(this);
        QString defaultPath = defaultDir;
        if (defaultPath.isEmpty() || !QDir(defaultPath).exists()) {
            defaultPath = QDir::homePath();
        }
        m_txtPath->setText(QDir(defaultPath).filePath("new_disk.vhd"));
        pathLayout->addWidget(m_txtPath);

        QPushButton* btnBrowse = new QPushButton("Browse...", this);
        connect(btnBrowse, &QPushButton::clicked, this, &CreateVhdDialog::onBrowse);
        pathLayout->addWidget(btnBrowse);
        formLayout->addRow("Save To:", pathLayout);

        QHBoxLayout* sizeLayout = new QHBoxLayout();
        m_spinSize = new QSpinBox(this);
        m_spinSize->setRange(1, 1048576);
        m_spinSize->setValue(100);
        sizeLayout->addWidget(m_spinSize);

        m_comboUnit = new QComboBox(this);
        m_comboUnit->addItems({"MB", "GB"});
        sizeLayout->addWidget(m_comboUnit);
        formLayout->addRow("Disk Size:", sizeLayout);

        m_chkFormat = new QCheckBox("Format with FAT32 filesystem (Super Floppy / MiSTer compatible)", this);
        m_chkFormat->setChecked(true);
        formLayout->addRow("", m_chkFormat);

        mainLayout->addLayout(formLayout);

        QDialogButtonBox* btnBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(btnBox, &QDialogButtonBox::accepted, this, &CreateVhdDialog::onAccept);
        connect(btnBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
        mainLayout->addWidget(btnBox);
    }

    QString getVhdPath() const { return m_txtPath->text(); }
    qint64 getDiskSizeInBytes() const {
        qint64 size = m_spinSize->value();
        if (m_comboUnit->currentText() == "GB") {
            return size * 1024LL * 1024LL * 1024LL;
        }
        return size * 1024LL * 1024LL;
    }
    bool shouldFormatFat32() const { return m_chkFormat->isChecked(); }

private:
    void onBrowse() {
        QString currentPath = m_txtPath->text();
        QString selected = QFileDialog::getSaveFileName(this, "Save VHD File", currentPath, "VHD Images (*.vhd *.vhdx)");
        if (!selected.isEmpty()) {
            m_txtPath->setText(selected);
        }
    }

    void onAccept() {
        QString path = m_txtPath->text().trimmed();
        if (path.isEmpty()) {
            QMessageBox::warning(this, "Validation", "Please specify a target VHD path.");
            return;
        }
        if (QFile::exists(path)) {
            if (QMessageBox::question(this, "Overwrite File", "The file already exists. Do you want to overwrite it?") != QMessageBox::Yes) {
                return;
            }
        }
        accept();
    }

    QLineEdit* m_txtPath;
    QSpinBox* m_spinSize;
    QComboBox* m_comboUnit;
    QCheckBox* m_chkFormat;
};

static bool createVhdFile(const QString& filePath, qint64 sizeInBytes, bool formatFat32, QString& errorMsg) {
    uint64_t totalSectors = sizeInBytes / 512;
    uint16_t cyl = 0;
    uint8_t heads = 0;
    uint8_t spt = 0;

    if (totalSectors > 65535ULL * 16 * 255) {
        totalSectors = 65535ULL * 16 * 255;
    }

    if (totalSectors >= 17 * 4 * 1024) {
        spt = 63;
        heads = 16;
        cyl = totalSectors / spt / heads;
    } else {
        spt = 17;
        uint32_t cylTimesHeads = totalSectors / spt;
        heads = (cylTimesHeads + 1023) / 1024;
        if (heads < 4) {
            heads = 4;
        }
        if (cylTimesHeads >= (heads * 1024) || heads > 16) {
            spt = 31;
            heads = 16;
            cyl = totalSectors / spt / heads;
        } else {
            cyl = cylTimesHeads / heads;
        }
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadWrite)) {
        errorMsg = "Could not open file for writing: " + file.errorString();
        return false;
    }

    if (!file.resize(sizeInBytes)) {
        errorMsg = "Failed to allocate file size: " + file.errorString();
        file.close();
        return false;
    }
    file.close();

    if (formatFat32) {
        QString rawLabel = QFileInfo(filePath).baseName().trimmed().toUpper();
        QString cleanLabel;
        for (int i = 0; i < rawLabel.length(); ++i) {
            if (cleanLabel.length() >= 11) break;
            QChar c = rawLabel.at(i);
            if (c.isLetterOrNumber() || c == '_' || c == '-') {
                cleanLabel.append(c);
            } else if (c.isSpace()) {
                cleanLabel.append('_');
            }
        }
        if (cleanLabel.isEmpty()) {
            cleanLabel = "VHD_DISK";
        }

        QProcess proc;
        proc.start("mkfs.vfat", {"-I", "-n", cleanLabel, filePath});
        if (!proc.waitForFinished()) {
            errorMsg = "Formatting tool mkfs.vfat timed out.";
            QFile::remove(filePath);
            return false;
        }
        if (proc.exitCode() != 0) {
            QString err = proc.readAllStandardError();
            if (err.isEmpty()) err = "Exit code " + QString::number(proc.exitCode());
            errorMsg = "Formatting failed: " + err;
            QFile::remove(filePath);
            return false;
        }
    }

    if (!file.open(QIODevice::ReadWrite)) {
        errorMsg = "Could not open file to append VHD footer: " + file.errorString();
        return false;
    }

#pragma pack(push, 1)
    struct VhdFooter {
        char cookie[8];
        uint32_t features;
        uint32_t ffVersion;
        uint64_t dataOffset;
        uint32_t timestamp;
        char creatorApp[4];
        uint32_t creatorVersion;
        char creatorHostOs[4];
        uint64_t originalSize;
        uint64_t currentSize;
        struct {
            uint16_t cylinders;
            uint8_t heads;
            uint8_t sectorsPerTrack;
        } geometry;
        uint32_t diskType;
        uint32_t checksum;
        uint8_t uniqueId[16];
        uint8_t savedState;
        uint8_t reserved[427];
    } footer;
#pragma pack(pop)

    memset(&footer, 0, sizeof(footer));
    memcpy(footer.cookie, "conectix", 8);
    footer.features = qToBigEndian<uint32_t>(0x00000002);
    footer.ffVersion = qToBigEndian<uint32_t>(0x00010000);
    footer.dataOffset = qToBigEndian<uint64_t>(0xFFFFFFFFFFFFFFFF);

    QDateTime epoch(QDate(2000, 1, 1), QTime(0, 0, 0), QTimeZone::UTC);
    uint32_t vhdTimestamp = epoch.secsTo(QDateTime::currentDateTimeUtc());
    footer.timestamp = qToBigEndian<uint32_t>(vhdTimestamp);

    memcpy(footer.creatorApp, "amif", 4);
    footer.creatorVersion = qToBigEndian<uint32_t>(0x00010000);
    memcpy(footer.creatorHostOs, "Lx  ", 4);
    footer.originalSize = qToBigEndian<uint64_t>(sizeInBytes);
    footer.currentSize = qToBigEndian<uint64_t>(sizeInBytes);
    footer.geometry.cylinders = qToBigEndian<uint16_t>(cyl);
    footer.geometry.heads = heads;
    footer.geometry.sectorsPerTrack = spt;
    footer.diskType = qToBigEndian<uint32_t>(2);

    QUuid uuid = QUuid::createUuid();
    memcpy(footer.uniqueId, uuid.toRfc4122().constData(), 16);

    uint32_t chk = 0;
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&footer);
    for (size_t i = 0; i < sizeof(footer); ++i) {
        if (i >= 64 && i < 68) continue;
        chk += bytes[i];
    }
    footer.checksum = qToBigEndian<uint32_t>(~chk);

    if (!file.seek(sizeInBytes)) {
        errorMsg = "Failed to seek to end of VHD file: " + file.errorString();
        file.close();
        return false;
    }

    if (file.write(reinterpret_cast<const char*>(&footer), sizeof(footer)) != sizeof(footer)) {
        errorMsg = "Failed to write VHD footer: " + file.errorString();
        file.close();
        return false;
    }

    file.close();
    return true;
}

void MainWindow::onCreateVhd() {
    QString currentDirPath;
    if (m_activePanel) {
        currentDirPath = m_activePanel->currentPath();
    }

    CreateVhdDialog dlg(currentDirPath, this);
    if (dlg.exec() == QDialog::Accepted) {
        QString vhdPath = dlg.getVhdPath();
        qint64 sizeBytes = dlg.getDiskSizeInBytes();
        sizeBytes = (sizeBytes + 511) & ~511;
        bool formatFat32 = dlg.shouldFormatFat32();

        QProgressDialog progress("Creating Virtual Hard Disk...", "Cancel", 0, 0, this);
        progress.setWindowModality(Qt::WindowModal);
        progress.show();
        QApplication::processEvents();

        QString errorMsg;
        bool success = createVhdFile(vhdPath, sizeBytes, formatFat32, errorMsg);

        progress.close();

        if (success) {
            QMessageBox::information(this, "Success", QString("VHD file created successfully at:\n%1").arg(vhdPath));
            if (m_activePanel) {
                m_activePanel->refresh();
            }
        } else {
            QMessageBox::critical(this, "Error", QString("Failed to create VHD file:\n%1").arg(errorMsg));
        }
    }
}

void MainWindow::onImageConvert() {
    if (!m_activePanel) return;
    QStringList paths = m_activePanel->selectedPaths();
    QStringList imageExts = { "jpg", "jpeg", "png", "webp", "bmp" };
    QStringList selectedImages;
    for (const QString& path : paths) {
        if (imageExts.contains(QFileInfo(path).suffix().toLower())) {
            selectedImages.append(path);
        }
    }

    if (selectedImages.isEmpty()) {
        QMessageBox::information(this, "Batch Image Converter", "Please select one or more images (JPEG, PNG, WEBP, BMP) in the active panel first.");
        return;
    }

    ImageConverterDialog dlg(selectedImages, this);
    if (dlg.exec() == QDialog::Accepted) {
        m_activePanel->refresh();
    }
}

void MainWindow::onFolderImageRenamer() {
    QString initialDir = QDir::homePath();
    if (m_activePanel) {
        initialDir = m_activePanel->currentPath();
    }

    FolderImageRenamerDialog dlg(initialDir, this);
    dlg.exec();
    
    // Always refresh panels afterwards to reflect disk changes
    if (leftPanel()) leftPanel()->refresh();
    if (rightPanel()) rightPanel()->refresh();
}

void MainWindow::onTagsSidebarClicked(QListWidgetItem* item) {
    if (!item) return;
    if (!m_activePanel || !m_activePanel->proxyModel()) return;

    QString text = item->text();
    FileFilterProxyModel* model = m_activePanel->proxyModel();

    if (text == "Clear Tag Filter") {
        model->clearAdvancedFilters();
    } else {
        model->setTagFilter(text);
    }
}

void MainWindow::refreshTagsSidebar() {
    if (!m_tagsSidebar) return;
    m_tagsSidebar->clear();

    m_tagsSidebar->addItem("Clear Tag Filter");

    QStringList allTags = TagManager::instance().getAllTags();
    for (const QString& tag : allTags) {
        QListWidgetItem* item = new QListWidgetItem();
        item->setText(tag);
        item->setIcon(QApplication::style()->standardIcon(QStyle::SP_DirLinkIcon));
        m_tagsSidebar->addItem(item);
    }
}

void MainWindow::onProcessManagerAction() {
    ProcessManagerDialog dlg(this);
    dlg.exec();
}

void MainWindow::onEncryptVault() {
    QString activePath;
    if (m_activePanel) {
        QStringList paths = m_activePanel->selectedPaths();
        if (!paths.isEmpty()) activePath = paths.first();
    }
    VaultDialog dlg(true, activePath, this);
    if (dlg.exec() == QDialog::Accepted && m_activePanel) {
        m_activePanel->refresh();
    }
}

void MainWindow::onDecryptVault() {
    QString activePath;
    if (m_activePanel) {
        QStringList paths = m_activePanel->selectedPaths();
        if (!paths.isEmpty() && QFileInfo(paths.first()).suffix().toLower() == "vault") {
            activePath = paths.first();
        }
    }
    VaultDialog dlg(false, activePath, this);
    if (dlg.exec() == QDialog::Accepted && m_activePanel) {
        m_activePanel->refresh();
        registerDecryptedVault(dlg.decryptedPath(), dlg.vaultPath(), dlg.password());
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    QSettings settings("Amifiles", "Amifiles");
    if (m_actAutoSaveLayout && m_actAutoSaveLayout->isChecked()) {
        settings.setValue("window/geometry", saveGeometry());
        settings.setValue("window/state", saveState());
    }
    if (m_trayIcon) {
        m_trayIcon->hide();
    }
    QMainWindow::closeEvent(event);
    QApplication::quit();
}

QMenu* MainWindow::createPopupMenu() {
    QMenu* menu = QMainWindow::createPopupMenu();
    if (!menu) {
        menu = new QMenu(this);
    }
    
    menu->addSeparator();
    QAction* actConfigure = menu->addAction("Folder Profiles & Layouts...");
    QAction* actSaveFolder = menu->addAction("Save Current Layout as Folder Profile...");

    QMenu* menuApplyProfile = menu->addMenu("Apply Profile Layout to Current Folder");
    for (const auto& r : m_folderRules) {
        if (!r.name.isEmpty()) {
            QString profileName = r.name;
            QAction* act = menuApplyProfile->addAction(profileName);
            connect(act, &QAction::triggered, this, [this, profileName]() {
                onApplyProfileToCurrentFolder(profileName);
            });
        }
    }

    QAction* actSaveDefault = menu->addAction("Save Current Layout as Default Profile");
    QAction* actLoadDefault = menu->addAction("Load Default Profile");
    
    connect(actConfigure, &QAction::triggered, this, &MainWindow::onConfigureFolderLayouts);
    connect(actSaveFolder, &QAction::triggered, this, &MainWindow::onSaveFolderProfileForCurrentDir);
    connect(actSaveDefault, &QAction::triggered, this, &MainWindow::onSaveDefaultProfile);
    connect(actLoadDefault, &QAction::triggered, this, &MainWindow::onLoadDefaultProfile);
    
    return menu;
}

void MainWindow::onSaveLayoutNow() {
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("window/geometry", saveGeometry());
    settings.setValue("window/state", saveState());
    QMessageBox::information(this, "Save Layout", "Current layout (toolbar positions and window size) saved successfully!");
}

void MainWindow::onResetLayout() {
    QSettings settings("Amifiles", "Amifiles");
    settings.remove("window/geometry");
    settings.remove("window/state");
    settings.remove("custom_toolbars_v1");

    rebuildToolBars();

    QMessageBox::information(this, "Reset Layout", "Window geometry and toolbar layouts reset to default successfully!");
}

QJsonObject MainWindow::ruleToJson(const FolderLayoutRule& r) {
    QJsonObject obj;
    obj["name"] = r.name;
    obj["ruleType"] = r.ruleType;
    obj["value"] = r.value;
    obj["viewMode"] = r.viewMode;
    obj["customButtons"] = QJsonArray::fromStringList(r.customButtons);
    obj["autoApply"] = r.autoApply;
    
    obj["overrideDrivesToolbar"] = r.overrideDrivesToolbar;
    obj["drivesToolbarVisible"] = r.drivesToolbarVisible;
    obj["overrideCenterOps"] = r.overrideCenterOps;
    obj["centerOpsVisible"] = r.centerOpsVisible;
    obj["overrideConsole"] = r.overrideConsole;
    obj["consoleVisible"] = r.consoleVisible;
    obj["overridePreview"] = r.overridePreview;
    obj["previewVisible"] = r.previewVisible;
    obj["overrideFavoritesSidebar"] = r.overrideFavoritesSidebar;
    obj["favoritesSidebarVisible"] = r.favoritesSidebarVisible;
    obj["overrideZenMode"] = r.overrideZenMode;
    obj["zenModeActive"] = r.zenModeActive;
    obj["overrideBuiltinPlayerDoubleclick"] = r.overrideBuiltinPlayerDoubleclick;
    obj["builtinPlayerDoubleclick"] = r.builtinPlayerDoubleclick;
    obj["overrideFullScreenPlayer"] = r.overrideFullScreenPlayer;
    obj["fullScreenPlayerActive"] = r.fullScreenPlayerActive;
    obj["overrideVisualizer"] = r.overrideVisualizer;
    obj["visualizerActive"] = r.visualizerActive;
    obj["overrideDualPane"] = r.overrideDualPane;
    obj["dualPaneActive"] = r.dualPaneActive;
    obj["overrideHorizontalSplit"] = r.overrideHorizontalSplit;
    obj["horizontalSplitActive"] = r.horizontalSplitActive;
    obj["overrideCasingOverlays"] = r.overrideCasingOverlays;
    obj["casingOverlaysActive"] = r.casingOverlaysActive;
    obj["overrideSmartHome"] = r.overrideSmartHome;
    obj["smartHomeEnabled"] = r.smartHomeEnabled;

    obj["overrideToolbars"] = r.overrideToolbars;
    obj["selectedToolbars"] = QJsonArray::fromStringList(r.selectedToolbars);
    obj["overrideMenus"] = r.overrideMenus;
    obj["selectedMenus"] = QJsonArray::fromStringList(r.selectedMenus);
    
    obj["useBgColor"] = r.useBgColor;
    obj["bgColor"] = r.bgColor;
    obj["useBgImage"] = r.useBgImage;
    obj["bgImage"] = r.bgImage;
    obj["bgOpacity"] = r.bgOpacity;
    obj["windowState"] = QString::fromLatin1(r.windowState.toBase64());
    
    obj["hasTabsSnapshot"] = r.hasTabsSnapshot;
    obj["leftPaths"] = QJsonArray::fromStringList(r.leftPaths);
    obj["leftActiveIndex"] = r.leftActiveIndex;
    obj["rightPaths"] = QJsonArray::fromStringList(r.rightPaths);
    obj["rightActiveIndex"] = r.rightActiveIndex;
    obj["linkedProfile"] = r.linkedProfile;
    obj["entryCommand"] = r.entryCommand;
    obj["subfolderDepth"] = r.subfolderDepth;
    obj["isLocked"] = r.isLocked;
    return obj;
}

FolderLayoutRule MainWindow::jsonToRule(const QJsonObject& obj) {
    FolderLayoutRule r;
    r.name = obj["name"].toString();
    r.linkedProfile = obj["linkedProfile"].toString("");
    r.ruleType = obj["ruleType"].toString();
    r.value = obj["value"].toString();
    r.entryCommand = obj["entryCommand"].toString("");
    r.subfolderDepth = obj["subfolderDepth"].toInt(3);
    r.viewMode = obj["viewMode"].toString("No Change");
    
    QJsonArray btns = obj["customButtons"].toArray();
    for (auto b : btns) r.customButtons.append(b.toString());
    
    r.autoApply = obj["autoApply"].toBool(true);
    
    r.overrideDrivesToolbar = obj["overrideDrivesToolbar"].toBool(false);
    r.drivesToolbarVisible = obj["drivesToolbarVisible"].toBool(false);
    r.overrideCenterOps = obj["overrideCenterOps"].toBool(false);
    r.centerOpsVisible = obj["centerOpsVisible"].toBool(false);
    r.overrideConsole = obj["overrideConsole"].toBool(false);
    r.consoleVisible = obj["consoleVisible"].toBool(false);
    r.overridePreview = obj["overridePreview"].toBool(false);
    r.previewVisible = obj["previewVisible"].toBool(false);
    r.overrideFavoritesSidebar = obj["overrideFavoritesSidebar"].toBool(false);
    r.favoritesSidebarVisible = obj["favoritesSidebarVisible"].toBool(false);
    r.overrideZenMode = obj["overrideZenMode"].toBool(false);
    r.zenModeActive = obj["zenModeActive"].toBool(false);
    r.overrideBuiltinPlayerDoubleclick = obj["overrideBuiltinPlayerDoubleclick"].toBool(false);
    r.builtinPlayerDoubleclick = obj["builtinPlayerDoubleclick"].toBool(false);
    r.overrideFullScreenPlayer = obj["overrideFullScreenPlayer"].toBool(false);
    r.fullScreenPlayerActive = obj["fullScreenPlayerActive"].toBool(false);
    r.overrideVisualizer = obj["overrideVisualizer"].toBool(false);
    r.visualizerActive = obj["visualizerActive"].toBool(false);
    r.overrideDualPane = obj["overrideDualPane"].toBool(false);
    r.dualPaneActive = obj["dualPaneActive"].toBool(false);
    r.overrideHorizontalSplit = obj["overrideHorizontalSplit"].toBool(false);
    r.horizontalSplitActive = obj["horizontalSplitActive"].toBool(false);
    r.overrideCasingOverlays = obj["overrideCasingOverlays"].toBool(false);
    r.casingOverlaysActive = obj["casingOverlaysActive"].toBool(false);
    r.overrideSmartHome = obj["overrideSmartHome"].toBool(false);
    r.smartHomeEnabled = obj["smartHomeEnabled"].toBool(true);

    r.overrideToolbars = obj["overrideToolbars"].toBool(false);
    QJsonArray tbs = obj["selectedToolbars"].toArray();
    for (auto tb : tbs) r.selectedToolbars.append(tb.toString());
    
    r.overrideMenus = obj["overrideMenus"].toBool(false);
    QJsonArray mns = obj["selectedMenus"].toArray();
    for (auto mn : mns) r.selectedMenus.append(mn.toString());
    
    r.useBgColor = obj["useBgColor"].toBool(false);
    r.bgColor = obj["bgColor"].toString();
    r.useBgImage = obj["useBgImage"].toBool(false);
    r.bgImage = obj["bgImage"].toString();
    r.bgOpacity = obj["bgOpacity"].toDouble(1.0);
    r.windowState = QByteArray::fromBase64(obj["windowState"].toString().toLatin1());
    
    r.hasTabsSnapshot = obj["hasTabsSnapshot"].toBool(false);
    
    QJsonArray lp = obj["leftPaths"].toArray();
    for (auto p : lp) r.leftPaths.append(p.toString());
    r.leftActiveIndex = obj["leftActiveIndex"].toInt(0);
    
    QJsonArray rp = obj["rightPaths"].toArray();
    for (auto p : rp) r.rightPaths.append(p.toString());
    r.rightActiveIndex = obj["rightActiveIndex"].toInt(0);
    r.isLocked = obj["isLocked"].toBool(false);
    return r;
}

void MainWindow::loadFolderRules() {
    m_folderRules.clear();
    QSettings settings("Amifiles", "Amifiles");
    
    bool forceInitv129 = !settings.value("folder_profiles_initialized_v129", false).toBool();
    if (settings.contains("folder_profiles_v1") && !forceInitv129) {
        QString jsonStr = settings.value("folder_profiles_v1").toString();
        QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
        QJsonArray arr = doc.array();
        for (int i = 0; i < arr.size(); ++i) {
            m_folderRules.append(jsonToRule(arr[i].toObject()));
        }
    } else {
        QString jsonStr = R"JSON([
    {
        "autoApply": true,
        "bgColor": "",
        "bgImage": "",
        "bgOpacity": 1,
        "builtinPlayerDoubleclick": false,
        "casingOverlaysActive": true,
        "centerOpsVisible": true,
        "consoleVisible": false,
        "customButtons": [],
        "drivesToolbarVisible": true,
        "dualPaneActive": false,
        "entryCommand": "",
        "favoritesSidebarVisible": false,
        "fullScreenPlayerActive": true,
        "hasTabsSnapshot": false,
        "horizontalSplitActive": false,
        "leftActiveIndex": 0,
        "leftPaths": [],
        "linkedProfile": "",
        "name": "Default",
        "overrideBuiltinPlayerDoubleclick": true,
        "overrideCasingOverlays": true,
        "overrideCenterOps": true,
        "overrideConsole": true,
        "overrideDrivesToolbar": true,
        "overrideDualPane": true,
        "overrideFavoritesSidebar": true,
        "overrideFullScreenPlayer": true,
        "overrideHorizontalSplit": true,
        "overrideMenus": true,
        "overridePreview": true,
        "overrideSmartHome": true,
        "overrideToolbars": true,
        "overrideVisualizer": true,
        "overrideZenMode": true,
        "previewVisible": false,
        "rightActiveIndex": 0,
        "rightPaths": [],
        "ruleType": "Path",
        "selectedMenus": ["Main Menu"],
        "selectedToolbars": ["tb_file_ops", "tb_drives"],
        "smartHomeEnabled": false,
        "subfolderDepth": 0,
        "useBgColor": false,
        "useBgImage": false,
        "value": "",
        "viewMode": "No Change",
        "visualizerActive": false,
        "windowState": "",
        "zenModeActive": false
    },
    {
        "autoApply": true,
        "bgColor": "",
        "bgImage": "",
        "bgOpacity": 1,
        "builtinPlayerDoubleclick": false,
        "casingOverlaysActive": false,
        "centerOpsVisible": false,
        "consoleVisible": false,
        "customButtons": [],
        "drivesToolbarVisible": false,
        "dualPaneActive": false,
        "entryCommand": "",
        "favoritesSidebarVisible": false,
        "fullScreenPlayerActive": false,
        "hasTabsSnapshot": false,
        "horizontalSplitActive": false,
        "leftActiveIndex": 0,
        "leftPaths": [],
        "linkedProfile": "",
        "name": "Movies",
        "overrideBuiltinPlayerDoubleclick": true,
        "overrideCasingOverlays": true,
        "overrideCenterOps": false,
        "overrideConsole": true,
        "overrideDrivesToolbar": true,
        "overrideDualPane": true,
        "overrideFavoritesSidebar": true,
        "overrideFullScreenPlayer": true,
        "overrideHorizontalSplit": true,
        "overrideMenus": false,
        "overridePreview": true,
        "overrideSmartHome": true,
        "overrideToolbars": false,
        "overrideVisualizer": true,
        "overrideZenMode": true,
        "previewVisible": true,
        "rightActiveIndex": 0,
        "rightPaths": [],
        "ruleType": "Category",
        "selectedMenus": [],
        "selectedToolbars": [],
        "smartHomeEnabled": true,
        "subfolderDepth": 1,
        "useBgColor": false,
        "useBgImage": false,
        "value": "Videos",
        "viewMode": "TV Shows Full Screen",
        "visualizerActive": false,
        "windowState": "",
        "zenModeActive": false
    },
    {
        "autoApply": true,
        "bgColor": "",
        "bgImage": "",
        "bgOpacity": 1,
        "builtinPlayerDoubleclick": false,
        "casingOverlaysActive": false,
        "centerOpsVisible": false,
        "consoleVisible": false,
        "customButtons": [],
        "drivesToolbarVisible": false,
        "dualPaneActive": false,
        "entryCommand": "",
        "favoritesSidebarVisible": false,
        "fullScreenPlayerActive": false,
        "hasTabsSnapshot": false,
        "horizontalSplitActive": false,
        "leftActiveIndex": 0,
        "leftPaths": [],
        "linkedProfile": "",
        "name": "TV Shows",
        "overrideBuiltinPlayerDoubleclick": true,
        "overrideCasingOverlays": true,
        "overrideCenterOps": false,
        "overrideConsole": true,
        "overrideDrivesToolbar": true,
        "overrideDualPane": true,
        "overrideFavoritesSidebar": true,
        "overrideFullScreenPlayer": true,
        "overrideHorizontalSplit": true,
        "overrideMenus": false,
        "overridePreview": true,
        "overrideSmartHome": true,
        "overrideToolbars": false,
        "overrideVisualizer": true,
        "overrideZenMode": true,
        "previewVisible": true,
        "rightActiveIndex": 0,
        "rightPaths": [],
        "ruleType": "Category",
        "selectedMenus": [],
        "selectedToolbars": [],
        "smartHomeEnabled": true,
        "subfolderDepth": 3,
        "useBgColor": false,
        "useBgImage": false,
        "value": "Videos",
        "viewMode": "TV Shows Full Screen",
        "visualizerActive": false,
        "windowState": "",
        "zenModeActive": false
    },
    {
        "autoApply": true,
        "bgColor": "",
        "bgImage": "",
        "bgOpacity": 1,
        "builtinPlayerDoubleclick": false,
        "casingOverlaysActive": false,
        "centerOpsVisible": false,
        "consoleVisible": false,
        "customButtons": [],
        "drivesToolbarVisible": true,
        "dualPaneActive": false,
        "entryCommand": "",
        "favoritesSidebarVisible": true,
        "fullScreenPlayerActive": false,
        "hasTabsSnapshot": false,
        "horizontalSplitActive": false,
        "leftActiveIndex": 0,
        "leftPaths": [],
        "linkedProfile": "",
        "name": "Pictures",
        "overrideBuiltinPlayerDoubleclick": true,
        "overrideCasingOverlays": true,
        "overrideCenterOps": false,
        "overrideConsole": true,
        "overrideDrivesToolbar": true,
        "overrideDualPane": true,
        "overrideFavoritesSidebar": true,
        "overrideFullScreenPlayer": true,
        "overrideHorizontalSplit": true,
        "overrideMenus": true,
        "overridePreview": true,
        "overrideSmartHome": true,
        "overrideToolbars": false,
        "overrideVisualizer": true,
        "overrideZenMode": true,
        "previewVisible": false,
        "rightActiveIndex": 0,
        "rightPaths": [],
        "ruleType": "Category",
        "selectedMenus": ["Main Menu"],
        "selectedToolbars": [],
        "smartHomeEnabled": true,
        "subfolderDepth": 0,
        "useBgColor": false,
        "useBgImage": false,
        "value": "Images",
        "viewMode": "Filmstrip",
        "visualizerActive": false,
        "windowState": "",
        "zenModeActive": false
    },
    {
        "autoApply": true,
        "bgColor": "",
        "bgImage": "",
        "bgOpacity": 1,
        "builtinPlayerDoubleclick": false,
        "casingOverlaysActive": false,
        "centerOpsVisible": false,
        "consoleVisible": false,
        "customButtons": [],
        "drivesToolbarVisible": false,
        "dualPaneActive": false,
        "entryCommand": "",
        "favoritesSidebarVisible": false,
        "fullScreenPlayerActive": false,
        "hasTabsSnapshot": false,
        "horizontalSplitActive": false,
        "leftActiveIndex": 0,
        "leftPaths": [],
        "linkedProfile": "",
        "name": "Music Full Screen",
        "overrideBuiltinPlayerDoubleclick": true,
        "overrideCasingOverlays": true,
        "overrideCenterOps": false,
        "overrideConsole": true,
        "overrideDrivesToolbar": false,
        "overrideDualPane": true,
        "overrideFavoritesSidebar": true,
        "overrideFullScreenPlayer": true,
        "overrideHorizontalSplit": true,
        "overrideMenus": false,
        "overridePreview": true,
        "overrideSmartHome": true,
        "overrideToolbars": false,
        "overrideVisualizer": true,
        "overrideZenMode": true,
        "previewVisible": false,
        "rightActiveIndex": 0,
        "rightPaths": [],
        "ruleType": "Category",
        "selectedMenus": [],
        "selectedToolbars": [],
        "smartHomeEnabled": true,
        "subfolderDepth": 0,
        "useBgColor": false,
        "useBgImage": false,
        "value": "music",
        "viewMode": "Music Full Screen",
        "visualizerActive": false,
        "windowState": "",
        "zenModeActive": false
    },
    {
        "autoApply": true,
        "bgColor": "",
        "bgImage": "",
        "bgOpacity": 1,
        "builtinPlayerDoubleclick": false,
        "casingOverlaysActive": false,
        "centerOpsVisible": false,
        "consoleVisible": false,
        "customButtons": [],
        "drivesToolbarVisible": false,
        "dualPaneActive": true,
        "entryCommand": "",
        "favoritesSidebarVisible": false,
        "fullScreenPlayerActive": false,
        "hasTabsSnapshot": false,
        "horizontalSplitActive": false,
        "leftActiveIndex": 0,
        "leftPaths": [],
        "linkedProfile": "",
        "name": "Dual Pain View",
        "overrideBuiltinPlayerDoubleclick": true,
        "overrideCasingOverlays": true,
        "overrideCenterOps": false,
        "overrideConsole": true,
        "overrideDrivesToolbar": false,
        "overrideDualPane": true,
        "overrideFavoritesSidebar": true,
        "overrideFullScreenPlayer": true,
        "overrideHorizontalSplit": true,
        "overrideMenus": true,
        "overridePreview": true,
        "overrideSmartHome": true,
        "overrideToolbars": true,
        "overrideVisualizer": true,
        "overrideZenMode": true,
        "previewVisible": false,
        "rightActiveIndex": 0,
        "rightPaths": [],
        "ruleType": "Category",
        "selectedMenus": ["Main Menu"],
        "selectedToolbars": ["tb_file_ops", "tb_view_ops", "tb_drives", "tb_center_ops"],
        "smartHomeEnabled": true,
        "subfolderDepth": 0,
        "useBgColor": false,
        "useBgImage": false,
        "value": "",
        "viewMode": "List",
        "visualizerActive": false,
        "windowState": "",
        "zenModeActive": false
    },
    {
        "autoApply": true,
        "bgColor": "",
        "bgImage": "",
        "bgOpacity": 1,
        "builtinPlayerDoubleclick": false,
        "casingOverlaysActive": false,
        "centerOpsVisible": false,
        "consoleVisible": false,
        "customButtons": [],
        "drivesToolbarVisible": false,
        "dualPaneActive": false,
        "entryCommand": "",
        "favoritesSidebarVisible": false,
        "fullScreenPlayerActive": false,
        "hasTabsSnapshot": false,
        "horizontalSplitActive": false,
        "leftActiveIndex": 0,
        "leftPaths": [],
        "linkedProfile": "",
        "name": "Movies Night",
        "overrideBuiltinPlayerDoubleclick": true,
        "overrideCasingOverlays": true,
        "overrideCenterOps": false,
        "overrideConsole": true,
        "overrideDrivesToolbar": true,
        "overrideDualPane": true,
        "overrideFavoritesSidebar": true,
        "overrideFullScreenPlayer": true,
        "overrideHorizontalSplit": true,
        "overrideMenus": false,
        "overridePreview": true,
        "overrideSmartHome": true,
        "overrideToolbars": false,
        "overrideVisualizer": true,
        "overrideZenMode": true,
        "previewVisible": false,
        "rightActiveIndex": 0,
        "rightPaths": [],
        "ruleType": "Category",
        "selectedMenus": [],
        "selectedToolbars": [],
        "smartHomeEnabled": true,
        "subfolderDepth": 1,
        "useBgColor": false,
        "useBgImage": false,
        "value": "Videos",
        "viewMode": "Movies Full Screen",
        "visualizerActive": false,
        "windowState": "",
        "zenModeActive": true
    },
    {
        "autoApply": true,
        "bgColor": "",
        "bgImage": "",
        "bgOpacity": 1,
        "builtinPlayerDoubleclick": false,
        "casingOverlaysActive": false,
        "centerOpsVisible": false,
        "consoleVisible": false,
        "customButtons": [],
        "drivesToolbarVisible": false,
        "dualPaneActive": true,
        "entryCommand": "",
        "favoritesSidebarVisible": false,
        "fullScreenPlayerActive": false,
        "hasTabsSnapshot": false,
        "horizontalSplitActive": false,
        "leftActiveIndex": 0,
        "leftPaths": [],
        "linkedProfile": "",
        "name": "Lift Side File with Preview pain",
        "overrideBuiltinPlayerDoubleclick": true,
        "overrideCasingOverlays": true,
        "overrideCenterOps": false,
        "overrideConsole": true,
        "overrideDrivesToolbar": false,
        "overrideDualPane": true,
        "overrideFavoritesSidebar": true,
        "overrideFullScreenPlayer": true,
        "overrideHorizontalSplit": true,
        "overrideMenus": true,
        "overridePreview": true,
        "overrideSmartHome": true,
        "overrideToolbars": true,
        "overrideVisualizer": true,
        "overrideZenMode": true,
        "previewVisible": true,
        "rightActiveIndex": 0,
        "rightPaths": [],
        "ruleType": "Category",
        "selectedMenus": ["Main Menu"],
        "selectedToolbars": ["tb_file_ops", "tb_view_ops", "tb_drives", "tb_center_ops"],
        "smartHomeEnabled": true,
        "subfolderDepth": 0,
        "useBgColor": false,
        "useBgImage": false,
        "value": "",
        "viewMode": "List",
        "visualizerActive": false,
        "windowState": "",
        "zenModeActive": false
    }
])JSON";
        QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
        QJsonArray arr = doc.array();
        for (int i = 0; i < arr.size(); ++i) {
            m_folderRules.append(jsonToRule(arr[i].toObject()));
        }
        saveFolderRules();
        settings.setValue("folder_profiles_initialized_v129", true);
    }
}

void MainWindow::saveFolderRules() {
    QSettings settings("Amifiles", "Amifiles");
    QJsonArray arr;
    for (const auto& r : m_folderRules) {
        arr.append(ruleToJson(r));
    }
    QJsonDocument doc(arr);
    settings.setValue("folder_profiles_v1", QString::fromUtf8(doc.toJson(QJsonDocument::Compact)));
    settings.sync();
}

void MainWindow::refreshAllDashboards() {
    for (int i = 0; i < m_leftTabWidget->count(); ++i) {
        FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
        if (p) p->refreshHomeDashboard();
    }
    for (int i = 0; i < m_rightTabWidget->count(); ++i) {
        FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
        if (p) p->refreshHomeDashboard();
    }
}

bool MainWindow::isToolbarDefaultVisible(const QString& toolbarId) {
    QSettings settings("Amifiles", "Amifiles");
    QString jsonStr = settings.value("custom_toolbars_v1").toString();
    if (!jsonStr.isEmpty()) {
        QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
        QJsonArray arr = doc.array();
        for (int i = 0; i < arr.size(); ++i) {
            QJsonObject tbObj = arr[i].toObject();
            if (tbObj["id"].toString() == toolbarId) {
                return tbObj["visible"].toBool(true);
            }
        }
    }
    return true;
}

void MainWindow::applyProfile(const FolderLayoutRule& r, FilePanel* targetPanel) {
    if (!targetPanel) targetPanel = m_activePanel;
    if (!targetPanel) return;

    m_isApplyingFolderProfile = true;
    m_activeFolderRule = r;
    m_hasActiveFolderRule = true;

    bool isDefaultProfile = (r.name.toLower() == "default");

    if (!m_isInitializing) {
        if (!r.windowState.isEmpty()) {
            restoreState(r.windowState);
        } else {
            QSettings settings("Amifiles", "Amifiles");
            QByteArray defaultState = settings.value("window/state").toByteArray();
            if (!defaultState.isEmpty()) {
                restoreState(defaultState);
            }
        }
        onActivePanelViewModeChanged();
    }

    FolderLayoutRule def = isDefaultProfile ? r : getDefaultRule();
    bool isSmart = targetPanel->currentPath().startsWith("smart://");

    // 1. View Mode (Bypass for smart dashboard views to prevent switching view stacks and crashing)
    if (!isSmart) {
        if (r.viewMode != "No Change" && !r.viewMode.isEmpty()) {
            if (r.viewMode == "List") targetPanel->setViewModeIndex(0);
            else if (r.viewMode == "Grid") targetPanel->setViewModeIndex(1);
            else if (r.viewMode == "Card") targetPanel->setViewModeIndex(2);
            else if (r.viewMode == "Miller") targetPanel->setViewModeIndex(3);
            else if (r.viewMode == "Timeline") targetPanel->setViewModeIndex(4);
            else if (r.viewMode == "Filmstrip") targetPanel->setViewModeIndex(5);
            else if (r.viewMode == "Theater" || r.viewMode == "Music Showcase" || r.viewMode == "Audio Showcase" || r.viewMode == "Audio Showcase (Classic)") targetPanel->setViewModeIndex(6);
            else if (r.viewMode == "Cinema Showcase" || r.viewMode == "Video Showcase" || r.viewMode == "Video Showcase (Classic)") targetPanel->setViewModeIndex(7);
            else if (r.viewMode == "Movies Full Screen" || r.viewMode == "Movie Showcase (v2)") targetPanel->setViewModeIndex(8);
            else if (r.viewMode == "TV Shows Full Screen" || r.viewMode == "TV Show Showcase (v2)") targetPanel->setViewModeIndex(9);
            else if (r.viewMode == "Music Full Screen" || r.viewMode == "Music Showcase (v2)") targetPanel->setViewModeIndex(10);
            else if (r.viewMode == "Cover Flow Carousel") targetPanel->setViewModeIndex(11);
        } else if (!isDefaultProfile && def.viewMode != "No Change" && !def.viewMode.isEmpty()) {
            if (def.viewMode == "List") targetPanel->setViewModeIndex(0);
            else if (def.viewMode == "Grid") targetPanel->setViewModeIndex(1);
            else if (def.viewMode == "Card") targetPanel->setViewModeIndex(2);
            else if (def.viewMode == "Miller") targetPanel->setViewModeIndex(3);
            else if (def.viewMode == "Timeline") targetPanel->setViewModeIndex(4);
            else if (def.viewMode == "Filmstrip") targetPanel->setViewModeIndex(5);
            else if (def.viewMode == "Theater" || def.viewMode == "Music Showcase" || def.viewMode == "Audio Showcase" || def.viewMode == "Audio Showcase (Classic)") targetPanel->setViewModeIndex(6);
            else if (def.viewMode == "Cinema Showcase" || def.viewMode == "Video Showcase" || def.viewMode == "Video Showcase (Classic)") targetPanel->setViewModeIndex(7);
            else if (def.viewMode == "Movies Full Screen" || def.viewMode == "Movie Showcase (v2)") targetPanel->setViewModeIndex(8);
            else if (def.viewMode == "TV Shows Full Screen" || def.viewMode == "TV Show Showcase (v2)") targetPanel->setViewModeIndex(9);
            else if (def.viewMode == "Music Full Screen" || def.viewMode == "Music Showcase (v2)") targetPanel->setViewModeIndex(10);
            else if (def.viewMode == "Cover Flow Carousel") targetPanel->setViewModeIndex(11);
        }
    }

    // 2. Toolbar filter
    m_activeToolbarFilter = r.customButtons;
    rebuildCustomToolBar();

    // 3. Visibility overrides
    if (r.overrideDrivesToolbar || isDefaultProfile) {
        m_actToggleDrivesToolbar->setChecked(r.drivesToolbarVisible);
        if (m_tbDrives) m_tbDrives->setVisible(r.drivesToolbarVisible);
    } else {
        m_actToggleDrivesToolbar->setChecked(def.drivesToolbarVisible);
        if (m_tbDrives) m_tbDrives->setVisible(def.drivesToolbarVisible);
    }
    if (r.overrideCenterOps || isDefaultProfile) {
        m_actToggleCenterOps->setChecked(r.centerOpsVisible);
        if (m_tbCenterOps) m_tbCenterOps->setVisible(r.centerOpsVisible && m_isDualPane);
    } else {
        m_actToggleCenterOps->setChecked(def.centerOpsVisible);
        if (m_tbCenterOps) m_tbCenterOps->setVisible(def.centerOpsVisible && m_isDualPane);
    }
    if (r.overrideConsole || isDefaultProfile) {
        m_actToggleConsole->setChecked(r.consoleVisible);
        if (m_bottomTabWidget) m_bottomTabWidget->setVisible(r.consoleVisible);
    } else {
        m_actToggleConsole->setChecked(def.consoleVisible);
        if (m_bottomTabWidget) m_bottomTabWidget->setVisible(def.consoleVisible);
    }
    if (r.overridePreview || isDefaultProfile) {
        m_actTogglePreview->setChecked(r.previewVisible);
        if (m_previewDock) m_previewDock->setVisible(r.previewVisible);
    } else {
        m_actTogglePreview->setChecked(def.previewVisible);
        if (m_previewDock) m_previewDock->setVisible(def.previewVisible);
    }
    if (r.overrideFavoritesSidebar || isDefaultProfile) {
        m_actToggleFavoritesSidebar->setChecked(r.favoritesSidebarVisible);
        if (m_sidebarTabWidget) m_sidebarTabWidget->setVisible(r.favoritesSidebarVisible);
    } else {
        m_actToggleFavoritesSidebar->setChecked(def.favoritesSidebarVisible);
        if (m_sidebarTabWidget) m_sidebarTabWidget->setVisible(def.favoritesSidebarVisible);
    }

    // 3b. Custom Toolbars visibility overrides
    bool showCenterOps = r.overrideToolbars && (r.selectedToolbars.contains("tb_center_ops") || r.selectedToolbars.contains("centerOpsBarWidget"));
    m_actToggleCenterOps->setChecked(showCenterOps);
    if (m_tbCenterOps) m_tbCenterOps->setVisible(showCenterOps && m_isDualPane);

    for (QToolBar* tb : m_dynamicToolBars) {
        bool isDrives = (tb->objectName() == "tb_drives" || tb->objectName() == "drivesToolBar");
        bool visible = r.overrideToolbars && (r.selectedToolbars.contains(tb->objectName()) || (isDrives && (r.selectedToolbars.contains("tb_drives") || r.selectedToolbars.contains("drivesToolBar"))));
        tb->setVisible(visible);
        if (isDrives) {
            m_actToggleDrivesToolbar->setChecked(visible);
        }
    }

    // 3c. Custom Menus visibility overrides
    bool showMenuBar = r.overrideMenus && (r.selectedMenus.contains("Main Menu") || r.selectedMenus.contains("main_menu") || r.selectedMenus.contains("menuBar"));
    if (menuBar()) {
        menuBar()->setVisible(showMenuBar);
    }
    for (QMenu* menu : m_customMenus) {
        if (menu->menuAction()) {
            bool visible = r.overrideMenus && r.selectedMenus.contains(menu->title());
            menu->menuAction()->setVisible(visible);
        }
    }

    // 4. Background styling
    if (r.useBgColor) {
        targetPanel->setCustomBgColor(r.bgColor);
    } else {
        targetPanel->setCustomBgColor("");
    }

    if (r.useBgImage) {
        targetPanel->setCustomBgImage(r.bgImage);
        targetPanel->setCustomBgOpacity(r.bgOpacity);
    } else {
        targetPanel->setCustomBgImage("");
        targetPanel->setCustomBgOpacity(1.0);
    }

    // 4b. Visualizer override
    if (r.overrideVisualizer || isDefaultProfile) {
        if (m_previewPanel) {
            m_previewPanel->setSpectrumVisualizerVisible(r.visualizerActive);
        }
    } else {
        if (m_previewPanel) {
            m_previewPanel->setSpectrumVisualizerVisible(def.visualizerActive);
        }
    }

    // 4c. Dual Pane override
    if (r.overrideDualPane || isDefaultProfile) {
        if (m_actToggleDualPane) {
            m_actToggleDualPane->setChecked(r.dualPaneActive);
            onToggleDualPane(r.dualPaneActive);
        }
    } else {
        if (m_actToggleDualPane) {
            m_actToggleDualPane->setChecked(def.dualPaneActive);
            onToggleDualPane(def.dualPaneActive);
        }
    }

    // 4d. Horizontal Split override
    if (r.overrideHorizontalSplit || isDefaultProfile) {
        if (m_actToggleHorizontalSplit) {
            m_actToggleHorizontalSplit->setChecked(r.horizontalSplitActive);
            onToggleHorizontalSplit(r.horizontalSplitActive);
        }
    } else {
        if (m_actToggleHorizontalSplit) {
            m_actToggleHorizontalSplit->setChecked(def.horizontalSplitActive);
            onToggleHorizontalSplit(def.horizontalSplitActive);
        }
    }

    // 4e. CD Casing Overlays override
    if (r.overrideCasingOverlays || isDefaultProfile) {
        if (m_actToggleCasingOverlays) {
            m_actToggleCasingOverlays->setChecked(r.casingOverlaysActive);
            onToggleCasingOverlays(r.casingOverlaysActive);
        }
    } else {
        if (m_actToggleCasingOverlays) {
            m_actToggleCasingOverlays->setChecked(def.casingOverlaysActive);
            onToggleCasingOverlays(def.casingOverlaysActive);
        }
    }

    // 4f. Smart Home Dashboard override
    if (r.overrideSmartHome || isDefaultProfile) {
        targetPanel->setSmartHomeEnabled(r.smartHomeEnabled);
        if (!isSmart && !r.smartHomeEnabled && targetPanel->currentPath() == "smart://home") {
            targetPanel->setPath(QDir::homePath());
        }
    } else {
        targetPanel->setSmartHomeEnabled(def.smartHomeEnabled);
        if (!isSmart && !def.smartHomeEnabled && targetPanel->currentPath() == "smart://home") {
            targetPanel->setPath(QDir::homePath());
        }
    }

    // 5. Tabs Snapshot (Bypass for smart dashboard views to prevent tabs replacement and navigation)
    if (!isSmart && r.hasTabsSnapshot && !r.leftPaths.isEmpty()) {
        m_activePanel = nullptr;
        while (m_leftTabWidget->count() > 0) {
            QWidget* w = m_leftTabWidget->widget(0);
            m_leftTabWidget->removeTab(0);
            delete w;
        }
        for (const QString& p : r.leftPaths) {
            createTab(m_leftTabWidget, p);
        }
        if (m_leftTabWidget->count() > 0) {
            m_leftTabWidget->setCurrentIndex(qBound(0, r.leftActiveIndex, m_leftTabWidget->count() - 1));
        }

        while (m_rightTabWidget->count() > 0) {
            QWidget* w = m_rightTabWidget->widget(0);
            m_rightTabWidget->removeTab(0);
            delete w;
        }
        for (const QString& p : r.rightPaths) {
            createTab(m_rightTabWidget, p);
        }
        if (m_rightTabWidget->count() > 0) {
            m_rightTabWidget->setCurrentIndex(qBound(0, r.rightActiveIndex, m_rightTabWidget->count() - 1));
        }
        updateSiblingLinks();

        m_activePanel = leftPanel();
        if (!m_activePanel) m_activePanel = rightPanel();
        targetPanel = m_activePanel;
    }

    // 6. Doubleclick playback preference override
    bool isDoubleclickActive = false;
    if (r.overrideBuiltinPlayerDoubleclick) {
        isDoubleclickActive = r.builtinPlayerDoubleclick;
    } else {
        QSettings settings("Amifiles", "Amifiles");
        isDoubleclickActive = settings.value("preferences/builtin_player_doubleclick", false).toBool();
    }
    emit builtinPlayerDoubleclickChanged(isDoubleclickActive);
    
    if (r.overrideZenMode || isDefaultProfile) {
        setZenMode(r.zenModeActive);
    } else {
        setZenMode(def.zenModeActive);
    }

    targetPanel->updateThemeMusic();
    m_isApplyingFolderProfile = false;
    QTimer::singleShot(100, this, &MainWindow::apply5050Layouts);
}

void MainWindow::applyFolderRules(const QString& path, FilePanel* callingPanel) {
    if (m_isApplyingFolderProfile) return;
    if (!callingPanel) callingPanel = m_activePanel;
    if (!callingPanel) return;

    m_pendingProfilePath = path;
    m_pendingProfilePanel = callingPanel;

    QTimer::singleShot(0, this, [this, path, callingPanel]() {
        if (m_pendingProfilePath != path || m_pendingProfilePanel != callingPanel) return;
        m_pendingProfilePath.clear();
        m_pendingProfilePanel = nullptr;

        if (m_isApplyingFolderProfile) return;

        if (path.startsWith("smart://")) {
            // Reset to Default profile so layout remnants from other profiles (like preview pane) don't leak onto the dashboard
            FolderLayoutRule def = getDefaultRule();
            applyProfile(def, callingPanel);
            return;
        }

        if (m_previewDockAutoShownForPlayback) {
            m_previewDockAutoShownForPlayback = false;
            bool shouldShow = false;
            if (m_hasActiveFolderRule && m_activeFolderRule.overridePreview) {
                shouldShow = m_activeFolderRule.previewVisible;
            }
            if (m_actTogglePreview) {
                m_actTogglePreview->setChecked(shouldShow);
                if (m_previewDock) m_previewDock->setVisible(shouldShow);
            }
        }

        QSettings settings("Amifiles", "Amifiles");
        bool bypassRules = settings.value("preferences/bypass_folder_rules", false).toBool();
        if (bypassRules) {
            return;
        }

        FolderLayoutRule matchedRule;
        bool foundMatch = false;
        // 1. Path matching (with exact match preference and subfolder depth inheritance)
        int bestMatchDepth = 9999;
        for (const auto& r : m_folderRules) {
            if (!r.autoApply) continue;
            if (r.ruleType == "Path") {
                QString targetPath = QDir::cleanPath(r.value);
                QString currentCleanPath = QDir::cleanPath(path);

                if (currentCleanPath == targetPath) {
                    matchedRule = r;
                    foundMatch = true;
                    break;
                } else if (r.subfolderDepth > 0 && currentCleanPath.startsWith(targetPath + "/")) {
                    QString relPath = currentCleanPath.mid(targetPath.length() + 1);
                    int depth = relPath.split('/', Qt::SkipEmptyParts).size();
                    if (depth <= r.subfolderDepth || r.subfolderDepth >= 999) {
                        if (depth < bestMatchDepth) {
                            bestMatchDepth = depth;
                            matchedRule = r;
                            foundMatch = true;
                        }
                    }
                }
            }
        }

        // 2. Category matching
        if (!foundMatch) {
            QString category = detectFolderCategory(path);
            if (!category.isEmpty()) {
                for (const auto& r : m_folderRules) {
                    if (!r.autoApply) continue;
                    if (r.ruleType == "Category" && r.value == category) {
                        matchedRule = r;
                        foundMatch = true;
                        break;
                    }
                }
            }
        }

        // 3. Smart Rules extensions: Extensions, SizeGreater, Metadata matching
        if (!foundMatch) {
            for (const auto& r : m_folderRules) {
                if (!r.autoApply) continue;

                if (r.ruleType == "Extensions") {
                    QDir dir(path);
                    QStringList exts = r.value.split(',', Qt::SkipEmptyParts);
                    for (auto& ext : exts) ext = ext.trimmed().toLower();
                    
                    QFileInfoList fileList = dir.entryInfoList(QDir::Files);
                    bool extMatch = false;
                    for (const QFileInfo& fi : fileList) {
                        if (exts.contains(fi.suffix().toLower())) {
                            extMatch = true;
                            break;
                        }
                    }
                    if (extMatch) {
                        matchedRule = r;
                        foundMatch = true;
                        break;
                    }
                }
                else if (r.ruleType == "SizeGreater") {
                    qint64 thresholdMB = r.value.toLongLong();
                    qint64 totalSize = 0;
                    QDir dir(path);
                    QFileInfoList fileList = dir.entryInfoList(QDir::Files);
                    for (const QFileInfo& fi : fileList) {
                        totalSize += fi.size();
                    }
                    qint64 sizeMB = totalSize / (1024 * 1024);
                    if (sizeMB >= thresholdMB) {
                        matchedRule = r;
                        foundMatch = true;
                        break;
                    }
                }
                else if (r.ruleType == "Metadata") {
                    QStringList parts = r.value.split('=', Qt::SkipEmptyParts);
                    if (parts.size() == 2) {
                        QString key = parts[0].trimmed();
                        QString val = parts[1].trimmed();
                        QString tagVal = TagManager::instance().getCustomAttribute(path, key);
                        if (tagVal.compare(val, Qt::CaseInsensitive) == 0) {
                            matchedRule = r;
                            foundMatch = true;
                            break;
                        }
                    }
                }
            }
        }

        if (foundMatch) {
            if (!matchedRule.linkedProfile.isEmpty() && matchedRule.linkedProfile != matchedRule.name) {
                FolderLayoutRule inheritedRule = matchedRule;
                for (const auto& r : m_folderRules) {
                    if (r.name == matchedRule.linkedProfile) {
                        inheritedRule = r;
                        inheritedRule.name = matchedRule.name;
                        inheritedRule.ruleType = matchedRule.ruleType;
                        inheritedRule.value = matchedRule.value;
                        inheritedRule.autoApply = matchedRule.autoApply;
                        break;
                    }
                }
                applyProfile(inheritedRule, callingPanel);
            } else {
                applyProfile(matchedRule, callingPanel);
            }
        } else {
            FolderLayoutRule defaultRule;
            bool foundDefault = false;
            for (const auto& r : m_folderRules) {
                if (r.name.toLower() == "default") {
                    defaultRule = r;
                    foundDefault = true;
                    break;
                }
            }
            if (foundDefault) {
                if (!defaultRule.linkedProfile.isEmpty() && defaultRule.linkedProfile != defaultRule.name) {
                    FolderLayoutRule inheritedRule = defaultRule;
                    for (const auto& r : m_folderRules) {
                        if (r.name == defaultRule.linkedProfile) {
                            inheritedRule = r;
                            inheritedRule.name = defaultRule.name;
                            inheritedRule.ruleType = defaultRule.ruleType;
                            inheritedRule.value = defaultRule.value;
                            inheritedRule.autoApply = defaultRule.autoApply;
                            break;
                        }
                    }
                    applyProfile(inheritedRule, callingPanel);
                } else {
                    applyProfile(defaultRule, callingPanel);
                }
            } else {
                m_hasActiveFolderRule = false;
                m_isApplyingFolderProfile = true;
                
                QSettings settings("Amifiles", "Amifiles");
                QByteArray defaultState = settings.value("window/state").toByteArray();
                if (!defaultState.isEmpty()) {
                    restoreState(defaultState);
                    onActivePanelViewModeChanged();
                }

                callingPanel->setCustomBgColor("");
                if (!m_activeToolbarFilter.isEmpty()) {
                    m_activeToolbarFilter.clear();
                    rebuildCustomToolBar();
                }
                
                // Revert View Mode to default preferred view mode
                int defaultViewMode = settings.value("file_panel/view_mode_index", 0).toInt();
                callingPanel->setViewModeIndex(defaultViewMode);

                // Revert Toolbars to default config visibility
                QString tbJsonStr = settings.value("custom_toolbars_v1").toString();
                if (!tbJsonStr.isEmpty()) {
                    QJsonDocument doc = QJsonDocument::fromJson(tbJsonStr.toUtf8());
                    QJsonArray arr = doc.array();
                    for (int i = 0; i < arr.size(); ++i) {
                        QJsonObject tbObj = arr[i].toObject();
                        QString id = tbObj["id"].toString();
                        if (id == "tb_drives" || id == "drivesToolBar") continue;
                        bool visible = tbObj["visible"].toBool(true);
                        for (QToolBar* tb : m_dynamicToolBars) {
                            if (tb->objectName() == id) {
                                tb->setVisible(visible);
                                break;
                            }
                        }
                    }
                } else {
                    for (QToolBar* tb : m_dynamicToolBars) {
                        if (tb->objectName() == "tb_drives" || tb->objectName() == "drivesToolBar") continue;
                        tb->setVisible(true);
                    }
                }

                // Revert Custom Menus to all visible
                for (QMenu* menu : m_customMenus) {
                    if (menu->menuAction()) {
                        menu->menuAction()->setVisible(true);
                    }
                }

                bool drivesToolbar = settings.value("drives/toolbar_visible", true).toBool();
                bool centerOps = settings.value("layout/center_ops_visible", true).toBool();
                bool console = settings.value("console/visible", true).toBool();
                bool favorites = settings.value("favorites/sidebar_visible", false).toBool();
                bool zen = settings.value("preferences/zen_mode", false).toBool();
                bool dualPane = settings.value("preferences/dual_pane", true).toBool();
                bool horizontalSplit = settings.value("preferences/horizontal_split", false).toBool();
                bool casingOverlays = settings.value("preferences/casing_overlays", true).toBool();

                m_actToggleDrivesToolbar->setChecked(drivesToolbar);
                if (m_tbDrives) m_tbDrives->setVisible(drivesToolbar);
                
                m_actToggleCenterOps->setChecked(centerOps);
                if (m_tbCenterOps) m_tbCenterOps->setVisible(centerOps && m_isDualPane);
                
                m_actToggleConsole->setChecked(console);
                if (m_bottomTabWidget) m_bottomTabWidget->setVisible(console);
                
                m_actToggleFavoritesSidebar->setChecked(favorites);
                if (m_sidebarTabWidget) m_sidebarTabWidget->setVisible(favorites);
                
                setZenMode(zen);

                if (m_actToggleDualPane) {
                    m_actToggleDualPane->setChecked(dualPane);
                    onToggleDualPane(dualPane);
                }
                if (m_actToggleHorizontalSplit) {
                    m_actToggleHorizontalSplit->setChecked(horizontalSplit);
                    onToggleHorizontalSplit(horizontalSplit);
                }
                if (m_actToggleCasingOverlays) {
                    m_actToggleCasingOverlays->setChecked(casingOverlays);
                    onToggleCasingOverlays(casingOverlays);
                }

                if (m_previewPanel) {
                    bool prefVisualizer = settings.value("preview/show_spectrum_visualizer", true).toBool();
                    m_previewPanel->setSpectrumVisualizerVisible(prefVisualizer);
                }
                emit builtinPlayerDoubleclickChanged(settings.value("preferences/builtin_player_doubleclick", false).toBool());
                
                m_isApplyingFolderProfile = false;
            }
        }

        // Execute Folder Entry script/macro if matched and active
        if (foundMatch && !matchedRule.entryCommand.isEmpty() && m_lastEntryCommandPath != path) {
            m_lastEntryCommandPath = path;

            QProcess* proc = new QProcess(this);
            proc->setWorkingDirectory(path);
            
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert("AMIFILES_CURRENT_DIR", path);
            proc->setProcessEnvironment(env);
            
            proc->start("sh", {"-c", matchedRule.entryCommand});
            
            if (m_consolePanel) {
                m_consolePanel->appendSystem(QString("=== Auto Folder Entry Command Applied ==="));
                m_consolePanel->appendSystem(QString("Path: %1").arg(path));
                m_consolePanel->appendSystem(QString("Command: %1").arg(matchedRule.entryCommand));
            }
            
            connect(proc, &QProcess::finished, proc, &QObject::deleteLater);
        }
    });
}

QString MainWindow::detectFolderCategory(const QString& path) {
    QDir dir(path);
    if (!dir.exists()) return "";
    
    QFileInfoList list = dir.entryInfoList(QDir::Files);
    int musicCount = 0;
    int videoCount = 0;
    int imageCount = 0;
    int docCount = 0;
    
    QStringList musicExt = {"mp3", "wav", "flac", "ogg", "m4a"};
    QStringList videoExt = {"mp4", "avi", "mkv", "mov", "webm"};
    QStringList imageExt = {"jpg", "jpeg", "png", "webp", "bmp", "gif"};
    QStringList docExt   = {"txt", "pdf", "doc", "docx", "odt", "rtf", "html", "cpp", "h"};
    
    int limit = qMin(list.size(), 50);
    for (int i = 0; i < limit; ++i) {
        QString ext = list[i].suffix().toLower();
        if (musicExt.contains(ext)) musicCount++;
        else if (videoExt.contains(ext)) videoCount++;
        else if (imageExt.contains(ext)) imageCount++;
        else if (docExt.contains(ext)) docCount++;
    }
    
    int maxVal = qMax(qMax(musicCount, videoCount), qMax(imageCount, docCount));
    if (maxVal > 0) {
        if (maxVal == musicCount) return "Music";
        if (maxVal == videoCount) return "Videos";
        if (maxVal == imageCount) return "Images";
        if (maxVal == docCount) return "Documents";
    }
    return "";
}


void MainWindow::onConfigureFolderLayouts() {
    FolderLayoutDialog dlg(m_folderRules, m_customButtons, this);
    if (dlg.exec() == QDialog::Accepted) {
        QList<FolderLayoutRule> oldRules = m_folderRules;
        QList<FolderLayoutRule> newRules = dlg.rules();

        QSettings settings("Amifiles", "Amifiles");
        QStringList pinnedProfs = settings.value("dashboard/pinned_profiles").toStringList();
        QStringList pinnedFolders = settings.value("dashboard/pinned_folders").toStringList();
        bool pinnedProfsChanged = false;
        bool pinnedFoldersChanged = false;

        for (const auto& oldRule : oldRules) {
            bool stillExists = false;
            QString newName;
            for (const auto& newRule : newRules) {
                if (newRule.name == oldRule.name || (newRule.ruleType == oldRule.ruleType && newRule.value == oldRule.value)) {
                    stillExists = true;
                    newName = newRule.name;
                    break;
                }
            }

            if (!stillExists) {
                if (pinnedProfs.contains(oldRule.name)) {
                    pinnedProfs.removeAll(oldRule.name);
                    pinnedProfsChanged = true;
                }
                if (oldRule.ruleType == "Path" && !oldRule.value.isEmpty()) {
                    for (int i = 0; i < pinnedFolders.size(); ++i) {
                        if (pinnedFolders[i].startsWith(oldRule.value + ";")) {
                            pinnedFolders.removeAt(i);
                            pinnedFoldersChanged = true;
                            break;
                        }
                    }
                }
            } else if (newName != oldRule.name) {
                int idx = pinnedProfs.indexOf(oldRule.name);
                if (idx != -1) {
                    pinnedProfs[idx] = newName;
                    pinnedProfsChanged = true;
                }
            }
        }

        if (pinnedProfsChanged) {
            settings.setValue("dashboard/pinned_profiles", pinnedProfs);
        }
        if (pinnedFoldersChanged) {
            settings.setValue("dashboard/pinned_folders", pinnedFolders);
        }
        if (pinnedProfsChanged || pinnedFoldersChanged) {
            settings.sync();
        }

        m_folderRules = newRules;
        saveFolderRules();
        m_hasActiveFolderRule = false;
        refreshAllDashboards();

        if (m_activePanel) {
            applyFolderRules(m_activePanel->currentPath(), m_activePanel);
        }
    }
}

void MainWindow::onApplyProfileToCurrentFolder(const QString& profileName) {
    if (!m_activePanel) return;
    QString currentPath = m_activePanel->currentPath();
    if (currentPath.isEmpty()) return;

    FolderLayoutRule* existingRule = nullptr;
    for (auto& r : m_folderRules) {
        if (r.ruleType == "Path" && QDir::cleanPath(r.value) == QDir::cleanPath(currentPath)) {
            existingRule = &r;
            break;
        }
    }

    if (existingRule) {
        existingRule->linkedProfile = profileName;
    } else {
        FolderLayoutRule r;
        r.name = QString("%1 (%2)").arg(QFileInfo(currentPath).fileName()).arg(profileName);
        if (r.name.isEmpty()) {
            r.name = QString("Path (%1)").arg(profileName);
        }
        r.ruleType = "Path";
        r.value = currentPath;
        r.autoApply = true;
        r.linkedProfile = profileName;
        m_folderRules.append(r);
    }

    saveFolderRules();
    m_hasActiveFolderRule = false;
    applyFolderRules(currentPath);

    QMessageBox::information(this, "Profile Linked", 
        QString("Successfully linked folder '%1' to profile '%2'.\nIt will now inherit the '%2' layout settings.")
        .arg(QFileInfo(currentPath).fileName())
        .arg(profileName));
}

void MainWindow::onSaveFolderProfileForCurrentDir() {
    if (!m_activePanel) return;
    QString currentPath = m_activePanel->currentPath();
    if (currentPath.isEmpty()) {
        QMessageBox::warning(this, "Save Folder Profile", "Cannot save profile: Current directory path is empty!");
        return;
    }

    // Find if a rule for this path already exists
    int existingIndex = -1;
    for (int i = 0; i < m_folderRules.size(); ++i) {
        if (m_folderRules[i].ruleType == "Path" && m_folderRules[i].value == currentPath) {
            existingIndex = i;
            break;
        }
    }

    QString profileName;
    bool isUpdate = (existingIndex != -1);

    if (isUpdate) {
        if (m_folderRules[existingIndex].isLocked) {
            QMessageBox::warning(this, "Save Folder Profile",
                QString("The profile '%1' for this directory is currently locked.\n\nPlease unlock it in 'Folder Profiles & Layouts' first.").arg(m_folderRules[existingIndex].name));
            return;
        }
        profileName = m_folderRules[existingIndex].name;
        auto button = QMessageBox::question(this, "Save Folder Profile",
            QString("A profile named '%1' already exists for this directory:\n%2\n\nDo you want to update it with your current layout settings?").arg(profileName, currentPath),
            QMessageBox::Yes | QMessageBox::No);
        if (button != QMessageBox::Yes) {
            return;
        }
    } else {
        bool ok = false;
        QString defaultName = QFileInfo(currentPath).fileName();
        if (defaultName.isEmpty()) defaultName = "Root Folder";
        profileName = QInputDialog::getText(this, "Save Folder Profile",
            QString("Create new layout profile for directory:\n%1\n\nEnter profile name:").arg(currentPath),
            QLineEdit::Normal, defaultName, &ok).trimmed();
        if (!ok) return;
        if (profileName.isEmpty()) {
            profileName = defaultName;
        }
    }

    FolderLayoutRule r;
    r.name = profileName;
    r.ruleType = "Path";
    r.value = currentPath;
    r.autoApply = true;

    // 1. Capture View Mode
    int idx = m_activePanel->viewModeIndex();
    if (idx == 0) r.viewMode = "List";
    else if (idx == 1) r.viewMode = "Grid";
    else if (idx == 2) r.viewMode = "Card";
    else if (idx == 3) r.viewMode = "Miller";
    else if (idx == 4) r.viewMode = "Timeline";
    else if (idx == 5) r.viewMode = "Filmstrip";
    else if (idx == 6) r.viewMode = "Audio Showcase (Classic)";
    else if (idx == 7) r.viewMode = "Video Showcase (Classic)";
    else if (idx == 8) r.viewMode = "Movies Full Screen";
    else if (idx == 9) r.viewMode = "TV Shows Full Screen";
    else if (idx == 10) r.viewMode = "Music Full Screen";
    else if (idx == 11) r.viewMode = "Cover Flow Carousel";
    else r.viewMode = "No Change";

    // 2. Capture custom buttons filter list
    r.customButtons = m_activeToolbarFilter;

    // 3. Capture Visibility Overrides
    r.overrideDrivesToolbar = true;
    r.drivesToolbarVisible = (m_actToggleDrivesToolbar && m_actToggleDrivesToolbar->isChecked());

    r.overrideCenterOps = true;
    r.centerOpsVisible = (m_actToggleCenterOps && m_actToggleCenterOps->isChecked());

    r.overrideConsole = true;
    r.consoleVisible = (m_actToggleConsole && m_actToggleConsole->isChecked());

    r.overridePreview = true;
    r.previewVisible = (m_actTogglePreview && m_actTogglePreview->isChecked());

    r.overrideFavoritesSidebar = true;
    r.favoritesSidebarVisible = (m_actToggleFavoritesSidebar && m_actToggleFavoritesSidebar->isChecked());

    r.overrideZenMode = true;
    r.zenModeActive = m_zenMode;

    r.overrideBuiltinPlayerDoubleclick = true;
    r.builtinPlayerDoubleclick = isBuiltinPlayerDoubleclickActive();

    QSettings settings("Amifiles", "Amifiles");
    r.overrideFullScreenPlayer = true;
    r.fullScreenPlayerActive = settings.value("preview/auto_fullscreen", true).toBool();

    r.overrideVisualizer = true;
    r.visualizerActive = m_previewPanel ? m_previewPanel->isSpectrumVisualizerEnabled() : settings.value("preview/show_spectrum_visualizer", true).toBool();

    r.overrideDualPane = true;
    r.dualPaneActive = (m_actToggleDualPane && m_actToggleDualPane->isChecked());

    r.overrideHorizontalSplit = true;
    r.horizontalSplitActive = (m_actToggleHorizontalSplit && m_actToggleHorizontalSplit->isChecked());

    r.overrideCasingOverlays = true;
    r.casingOverlaysActive = (m_actToggleCasingOverlays && m_actToggleCasingOverlays->isChecked());

    r.overrideSmartHome = true;
    r.smartHomeEnabled = m_activePanel ? m_activePanel->isSmartHomeEnabled() : true;

    // 4. Capture Custom Background Color
    QString customBg = m_activePanel->customBgColor();
    if (!customBg.isEmpty()) {
        r.useBgColor = true;
        r.bgColor = customBg;
    } else {
        r.useBgColor = false;
        r.bgColor = "";
    }

    // 5. Capture Custom Toolbars visibility
    r.overrideToolbars = true;
    for (QToolBar* tb : m_dynamicToolBars) {
        if (tb && tb->isVisible()) {
            r.selectedToolbars.append(tb->objectName());
        }
    }

    // 6. Capture Custom Menus visibility
    r.overrideMenus = true;
    for (QMenu* menu : m_customMenus) {
        if (menu && menu->menuAction() && menu->menuAction()->isVisible()) {
            r.selectedMenus.append(menu->title());
        }
    }

    // 7. Capture Window/Toolbar states and positions
    r.windowState = saveState();

    // Save to list
    if (isUpdate) {
        m_folderRules[existingIndex] = r;
    } else {
        m_folderRules.append(r);
    }

    saveFolderRules();

    QMessageBox::information(this, "Save Folder Profile",
        QString("Folder layout profile '%1' has been saved successfully for folder:\n%2").arg(r.name, currentPath));
}

void MainWindow::onSaveDefaultProfile() {
    int defaultIndex = -1;
    for (int i = 0; i < m_folderRules.size(); ++i) {
        if (m_folderRules[i].name.toLower() == "default") {
            defaultIndex = i;
            break;
        }
    }

    if (defaultIndex != -1 && m_folderRules[defaultIndex].isLocked) {
        QMessageBox::warning(this, "Save Default Layout Profile",
            "The Default Layout Profile is currently locked to prevent modifications.\n\nPlease unlock it in 'Folder Profiles & Layouts' first.");
        return;
    }

    auto button = QMessageBox::question(this, "Save as Default Layout Profile",
        "Do you want to save the current window layout (views, toolbars positions, sidebars, et cetera) as your default layout profile?\n\nThis will apply to all directories that do not have a custom profile.",
        QMessageBox::Yes | QMessageBox::No);
    if (button != QMessageBox::Yes) {
        return;
    }

    FolderLayoutRule r;
    r.name = "Default";
    r.ruleType = "Path";
    r.value = "";
    r.autoApply = true;

    // 1. Capture View Mode
    if (m_activePanel) {
        int idx = m_activePanel->viewModeIndex();
        if (idx == 0) r.viewMode = "List";
        else if (idx == 1) r.viewMode = "Grid";
        else if (idx == 2) r.viewMode = "Card";
        else if (idx == 3) r.viewMode = "Miller";
        else if (idx == 4) r.viewMode = "Timeline";
        else if (idx == 5) r.viewMode = "Filmstrip";
        else if (idx == 6) r.viewMode = "Audio Showcase (Classic)";
        else if (idx == 7) r.viewMode = "Video Showcase (Classic)";
        else if (idx == 8) r.viewMode = "Movies Full Screen";
        else if (idx == 9) r.viewMode = "TV Shows Full Screen";
        else if (idx == 10) r.viewMode = "Music Full Screen";
        else if (idx == 11) r.viewMode = "Cover Flow Carousel";
        else r.viewMode = "No Change";
        
        // 4. Capture Custom Background Color
        QString customBg = m_activePanel->customBgColor();
        if (!customBg.isEmpty()) {
            r.useBgColor = true;
            r.bgColor = customBg;
        } else {
            r.useBgColor = false;
            r.bgColor = "";
        }
    } else {
        r.viewMode = "List";
        r.useBgColor = false;
        r.bgColor = "";
    }

    // 2. Capture custom buttons filter list
    r.customButtons = m_activeToolbarFilter;

    // 3. Capture Visibility Overrides
    r.overrideDrivesToolbar = true;
    r.drivesToolbarVisible = (m_actToggleDrivesToolbar && m_actToggleDrivesToolbar->isChecked());

    r.overrideCenterOps = true;
    r.centerOpsVisible = (m_actToggleCenterOps && m_actToggleCenterOps->isChecked());

    r.overrideConsole = true;
    r.consoleVisible = (m_actToggleConsole && m_actToggleConsole->isChecked());

    r.overridePreview = true;
    r.previewVisible = (m_actTogglePreview && m_actTogglePreview->isChecked());

    r.overrideFavoritesSidebar = true;
    r.favoritesSidebarVisible = (m_actToggleFavoritesSidebar && m_actToggleFavoritesSidebar->isChecked());

    r.overrideZenMode = true;
    r.zenModeActive = m_zenMode;

    r.overrideBuiltinPlayerDoubleclick = true;
    r.builtinPlayerDoubleclick = isBuiltinPlayerDoubleclickActive();

    QSettings settings("Amifiles", "Amifiles");
    r.overrideFullScreenPlayer = true;
    r.fullScreenPlayerActive = settings.value("preview/auto_fullscreen", true).toBool();

    r.overrideVisualizer = true;
    r.visualizerActive = m_previewPanel ? m_previewPanel->isSpectrumVisualizerEnabled() : settings.value("preview/show_spectrum_visualizer", true).toBool();

    r.overrideDualPane = true;
    r.dualPaneActive = (m_actToggleDualPane && m_actToggleDualPane->isChecked());

    r.overrideHorizontalSplit = true;
    r.horizontalSplitActive = (m_actToggleHorizontalSplit && m_actToggleHorizontalSplit->isChecked());

    r.overrideCasingOverlays = true;
    r.casingOverlaysActive = (m_actToggleCasingOverlays && m_actToggleCasingOverlays->isChecked());

    r.overrideSmartHome = true;
    r.smartHomeEnabled = m_activePanel ? m_activePanel->isSmartHomeEnabled() : true;

    // 5. Capture Custom Toolbars visibility
    r.overrideToolbars = true;
    for (QToolBar* tb : m_dynamicToolBars) {
        if (tb && tb->isVisible()) {
            r.selectedToolbars.append(tb->objectName());
        }
    }

    // 6. Capture Custom Menus visibility
    r.overrideMenus = true;
    for (QMenu* menu : m_customMenus) {
        if (menu && menu->menuAction() && menu->menuAction()->isVisible()) {
            r.selectedMenus.append(menu->title());
        }
    }

    // 7. Capture Window/Toolbar states and positions
    r.windowState = saveState();

    // Save to list
    if (defaultIndex != -1) {
        m_folderRules[defaultIndex] = r;
    } else {
        m_folderRules.prepend(r);
    }

    saveFolderRules();

    QMessageBox::information(this, "Save Default Layout Profile",
        "The Default Layout Profile has been updated successfully with your current layout settings.");
}

void MainWindow::onLoadDefaultProfile() {
    FolderLayoutRule defaultRule;
    bool foundDefault = false;
    for (const auto& r : m_folderRules) {
        if (r.name.toLower() == "default") {
            defaultRule = r;
            foundDefault = true;
            break;
        }
    }

    if (!foundDefault) {
        QMessageBox::warning(this, "Load Default Layout Profile", "No Default layout profile found in the profiles list!");
        return;
    }

    applyProfile(defaultRule, m_activePanel);
    QMessageBox::information(this, "Load Default Layout Profile", "Loaded and applied your Default layout profile settings.");
}

void MainWindow::adjustSplitterSizes() {
    if (!m_splitter) return;

    int totalWidth = m_splitter->width();
    bool sidebarVisible = m_sidebarTabWidget && m_sidebarTabWidget->isVisible();

    int sidebarWidth = sidebarVisible ? 180 : 0;
    int mainWidth = qMax(100, totalWidth - sidebarWidth);

    m_splitter->setSizes({sidebarWidth, mainWidth});
}

void MainWindow::apply5050Layouts() {
    if (m_dualSplitter && m_isDualPane) {
        QSettings settings("Amifiles", "Amifiles");
        bool alwaysCenter = settings.value("preferences/always_center_splitter", true).toBool();
        if (alwaysCenter) {
            int w = m_dualSplitter->width();
            int h = m_dualSplitter->height();
            bool isHorizontal = (m_dualSplitter->orientation() == Qt::Horizontal);
            int total = isHorizontal ? w : h;
            if (total > 100) {
                int centerSize = (m_tbCenterOps && m_tbCenterOps->isVisible()) ? (isHorizontal ? m_tbCenterOps->width() : m_tbCenterOps->height()) : 0;
                if (centerSize <= 0 && m_tbCenterOps && m_tbCenterOps->isVisible()) centerSize = 38;
                int sideSize = (total - centerSize) / 2;
                m_dualSplitter->setSizes({sideSize, centerSize, sideSize});
            }
        }
    }

    QSettings settings("Amifiles", "Amifiles");
    bool alwaysCenterPreview = settings.value("preferences/always_center_preview", true).toBool();
    if (alwaysCenterPreview && m_previewDock && m_previewDock->isVisible() && !m_previewDock->isFloating() && centralWidget()) {
        Qt::DockWidgetArea area = dockWidgetArea(m_previewDock);
        Qt::Orientation orient = (area == Qt::LeftDockWidgetArea || area == Qt::RightDockWidgetArea) ? Qt::Horizontal : Qt::Vertical;
        
        int centralSize = (orient == Qt::Horizontal) ? centralWidget()->width() : centralWidget()->height();
        int dockSize = (orient == Qt::Horizontal) ? m_previewDock->width() : m_previewDock->height();
        int total = centralSize + dockSize;
        if (total > 150) {
            resizeDocks({m_previewDock}, {total / 2}, orient);
        }
    }
}

void MainWindow::queueAdjustSplitterSizes() {
    QTimer::singleShot(0, this, &MainWindow::adjustSplitterSizes);
}

void MainWindow::updateLayoutLockState() {
    QSettings settings("Amifiles", "Amifiles");
    bool lockLayout = settings.value("preferences/lock_layout_in_showcase", true).toBool();
    
    bool inShowcase = false;
    if (m_activePanel) {
        int vm = m_activePanel->viewModeIndex();
        if (vm >= 7 && vm <= 10) {
            inShowcase = true;
        }
    }
    
    if (lockLayout && inShowcase) {
        if (m_isDualPane) {
            m_wasDualPaneBeforeLock = true;
            m_actToggleDualPane->setChecked(false);
            onToggleDualPane(false);
        }
        if (m_showPreview) {
            m_wasPreviewBeforeLock = true;
            m_actTogglePreview->setChecked(false);
            onTogglePreview(false);
        }
        if (m_actToggleDualPane) m_actToggleDualPane->setEnabled(false);
        if (m_actTogglePreview) m_actTogglePreview->setEnabled(false);
    } else {
        if (m_actToggleDualPane) m_actToggleDualPane->setEnabled(true);
        if (m_actTogglePreview) m_actTogglePreview->setEnabled(true);
        
        if (m_wasDualPaneBeforeLock) {
            m_wasDualPaneBeforeLock = false;
            m_actToggleDualPane->setChecked(true);
            onToggleDualPane(true);
        }
        if (m_wasPreviewBeforeLock) {
            m_wasPreviewBeforeLock = false;
            m_actTogglePreview->setChecked(true);
            onTogglePreview(true);
        }
    }
}

FolderLayoutRule MainWindow::getDefaultRule() {
    for (const auto& r : m_folderRules) {
        if (r.name.toLower() == "default") {
            return r;
        }
    }
    // Fallback default rule values
    FolderLayoutRule r;
    r.name = "Default";
    r.ruleType = "Path";
    r.value = "";
    r.autoApply = true;
    r.viewMode = "No Change";
    r.overrideConsole = true;
    r.consoleVisible = false;
    r.overrideDrivesToolbar = true;
    r.drivesToolbarVisible = true;
    r.overridePreview = true;
    r.previewVisible = false;
    r.overrideCenterOps = true;
    r.centerOpsVisible = true;
    r.overrideFavoritesSidebar = true;
    r.favoritesSidebarVisible = true;
    r.overrideZenMode = true;
    r.zenModeActive = false;
    r.overrideBuiltinPlayerDoubleclick = true;
    r.builtinPlayerDoubleclick = false;
    r.overrideFullScreenPlayer = true;
    r.fullScreenPlayerActive = true;
    r.overrideVisualizer = true;
    r.visualizerActive = true;
    r.overrideDualPane = true;
    r.dualPaneActive = true;
    r.overrideHorizontalSplit = true;
    r.horizontalSplitActive = false;
    r.overrideCasingOverlays = true;
    r.casingOverlaysActive = true;
    r.overrideSmartHome = true;
    r.smartHomeEnabled = true;
    return r;
}

#include "dynamicfavoritesdialog.h"

void MainWindow::onConfigureDynamicBookmarks() {
    DynamicFavoritesDialog dlg(this);
    dlg.exec();
}

void MainWindow::onExportCustomButtons() {
    QString fileName = QFileDialog::getSaveFileName(this, "Export Custom Buttons", QString(), "JSON Files (*.json)");
    if (fileName.isEmpty()) return;

    QJsonArray arr;
    for (const auto& btn : m_customButtons) {
        QJsonObject obj;
        obj["name"] = btn.name;
        obj["script"] = btn.script;
        obj["icon"] = btn.icon;
        arr.append(obj);
    }

    QJsonDocument doc(arr);
    QFile file(fileName);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(doc.toJson());
        file.close();
        statusBar()->showMessage("Custom script buttons exported successfully.", 3000);
    } else {
        QMessageBox::critical(this, "Error", "Could not save custom script buttons file.");
    }
}

void MainWindow::onImportCustomButtons() {
    QString fileName = QFileDialog::getOpenFileName(this, "Import Custom Buttons", QString(), "JSON Files (*.json)");
    if (fileName.isEmpty()) return;

    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::critical(this, "Error", "Could not open selected buttons file.");
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();

    if (!doc.isArray()) {
        QMessageBox::critical(this, "Error", "Selected file has an invalid format.");
        return;
    }

    QJsonArray arr = doc.array();
    QList<CustomButton> importedList;
    for (int i = 0; i < arr.size(); ++i) {
        QJsonObject obj = arr[i].toObject();
        QString name = obj["name"].toString();
        QString script = obj["script"].toString();
        QString icon = obj["icon"].toString();
        if (!name.isEmpty() && !script.isEmpty()) {
            importedList.append(CustomButton{name, script, icon});
        }
    }

    if (importedList.isEmpty()) {
        QMessageBox::warning(this, "Empty Import", "No valid custom script buttons found in file.");
        return;
    }

    QMessageBox msgBox(this);
    msgBox.setWindowTitle("Import Options");
    msgBox.setText(QString("Found %1 custom script buttons to import. Select how you want to apply them:").arg(importedList.size()));
    QPushButton* btnOverwrite = msgBox.addButton("Overwrite Existing", QMessageBox::ActionRole);
    QPushButton* btnMerge = msgBox.addButton("Merge / Append", QMessageBox::ActionRole);
    QPushButton* btnCancel = msgBox.addButton("Cancel", QMessageBox::RejectRole);
    
    msgBox.exec();

    if (msgBox.clickedButton() == btnCancel) return;

    if (msgBox.clickedButton() == btnOverwrite) {
        m_customButtons = importedList;
    } else if (msgBox.clickedButton() == btnMerge) {
        for (const auto& btn : importedList) {
            bool duplicate = false;
            for (const auto& existing : m_customButtons) {
                if (existing.name == btn.name) {
                    duplicate = true;
                    break;
                }
              }
              if (!duplicate) {
                  m_customButtons.append(btn);
              }
          }
      }

      saveCustomButtons();
      rebuildCustomToolBar();
      statusBar()->showMessage("Custom script buttons imported successfully.", 3000);
}

#include "schedulerdialog.h"
#include "autotagdialog.h"

void MainWindow::onConfigureBackupSchedule() {
    SchedulerDialog dlg(this);
    dlg.exec();
}

void MainWindow::onConfigureAutoTags() {
    AutoTagDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        if (leftPanel()) leftPanel()->refresh();
        if (rightPanel()) rightPanel()->refresh();
    }
}

#include "commandpalette.h"

void MainWindow::onCommandPaletteAction() {
    CommandPalette dlg(this);
    connect(&dlg, &CommandPalette::commandTriggered, this, &MainWindow::onCommandPaletteTriggered);
    dlg.move(x() + (width() - dlg.width()) / 2, y() + (height() - dlg.height()) / 3);
    dlg.exec();
}

void MainWindow::onCommandPaletteTriggered(const QString& action) {
    if (action == "view_details") {
        if (m_activePanel) m_activePanel->onViewModeChanged(0);
    } else if (action == "view_icons") {
        if (m_activePanel) m_activePanel->onViewModeChanged(1);
    } else if (action == "view_cards") {
        if (m_activePanel) m_activePanel->onViewModeChanged(2);
    } else if (action == "view_miller") {
        if (m_activePanel) m_activePanel->onViewModeChanged(3);
    } else if (action == "view_timeline") {
        if (m_activePanel) m_activePanel->onViewModeChanged(4);
    } else if (action == "view_filmstrip") {
        if (m_activePanel) m_activePanel->onViewModeChanged(5);
    } else if (action == "toggle_dual") {
        m_actToggleDualPane->toggle();
    } else if (action == "toggle_sidebar") {
        m_actToggleFavoritesSidebar->toggle();
    } else if (action == "toggle_age") {
        m_actToggleAgeColoring->toggle();
    } else if (action == "tool_image") {
        onImageConvert();
    } else if (action == "tool_diff") {
        onCompareSyncAction();
    } else if (action == "tool_duplicates") {
        onDuplicateFinderAction();
    } else if (action == "tool_autotags") {
        onConfigureAutoTags();
    } else if (action == "tool_autoorganizer") {
        onConfigureAutoOrganizer();
    } else if (action == "tool_remotemountmanager") {
        onRemoteMountsManager();
    } else if (action == "nav_up") {
        if (m_activePanel) m_activePanel->onNavigateUp();
    } else if (action == "nav_back") {
        if (m_activePanel) m_activePanel->onNavigateBack();
    } else if (action == "nav_forward") {
        if (m_activePanel) m_activePanel->onNavigateForward();
    } else if (action == "help_open") {
        onShowHelpAction();
    } else if (action == "tool_folder_diff") {
        onCompareSyncAction();
    } else if (action == "tool_encrypt") {
        onEncryptVault();
    } else if (action == "open_disk_dashboard") {
        if (m_activePanel) m_activePanel->setPath("smart://disk_dashboard");
    }
}

void MainWindow::onConfigureAutoOrganizer() {
    AutoOrganizerDialog dlg(this);
    dlg.exec();
}

void MainWindow::onRemoteMountsManager() {
    RemoteMountManager dlg(this);
    dlg.exec();
    updateDrivesList();
    QString path = dlg.targetNavigatePath();
    if (!path.isEmpty() && m_activePanel) {
        // Wait for the asynchronous GVFS mount point to become available in the filesystem
        int retries = 0;
        while (!QDir(path).exists() && retries < 20) {
            QThread::msleep(100);
            retries++;
        }
        m_activePanel->setPath(path);
    }
}

void MainWindow::onPreferencesAction() {
    PreferencesDialog dlg(this);
    connect(&dlg, &PreferencesDialog::preferencesChanged, this, [this]() {
        updateWidgetStylesheets();
        loadKeybindings();
        applyKeybindings();
        QSettings settings("Amifiles", "Amifiles");
        
        bool horizontalSplit = settings.value("preferences/horizontal_split", false).toBool();
        if (m_actToggleHorizontalSplit) m_actToggleHorizontalSplit->setChecked(horizontalSplit);
        onToggleHorizontalSplit(horizontalSplit);
        
        bool toolbarVisible = settings.value("drives/toolbar_visible", true).toBool();
        if (m_actToggleDrivesToolbar) m_actToggleDrivesToolbar->setChecked(toolbarVisible);
        if (m_tbDrives) m_tbDrives->setVisible(toolbarVisible);
        
        bool menuDrivesVisible = settings.value("drives/menu_visible", true).toBool();
        if (m_menuDrives && m_menuDrives->menuAction()) {
            m_menuDrives->menuAction()->setVisible(menuDrivesVisible);
        }
        
        bool previewMuted = settings.value("preview/muted", false).toBool();
        if (m_actMutePreview) m_actMutePreview->setChecked(previewMuted);
        if (m_previewPanel) {
            m_previewPanel->setMuted(previewMuted);
            m_previewPanel->setSpectrumVisualizerVisible(settings.value("preview/show_spectrum_visualizer", true).toBool());
            m_previewPanel->loadPreferences();
        }
        setBuiltinPlayerDoubleclickActive(settings.value("preferences/builtin_player_doubleclick", false).toBool());
        
        bool casingOverlays = settings.value("preferences/casing_overlays", true).toBool();
        if (m_actToggleCasingOverlays) m_actToggleCasingOverlays->setChecked(casingOverlays);
        onToggleCasingOverlays(casingOverlays);

        bool showHidden = settings.value("preferences/show_hidden_files", false).toBool();
        if (m_actShowHiddenFiles) m_actShowHiddenFiles->setChecked(showHidden);
        
        loadFolderRules();
        refreshAllDashboards();
        loadCustomButtons();
        rebuildCustomToolBar();
        rebuildCustomMenus();
        
        for (int i = 0; i < m_leftTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
            if (p) {
                if (p->currentPath() == "smart://home") {
                    p->setPath("smart://home");
                } else {
                    p->refresh();
                }
            }
        }
        for (int i = 0; i < m_rightTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
            if (p) {
                if (p->currentPath() == "smart://home") {
                    p->setPath("smart://home");
                } else {
                    p->refresh();
                }
            }
        }
        queueAdjustSplitterSizes();
        apply5050Layouts();
        updateLayoutLockState();
    });
    dlg.exec();
}

void MainWindow::onMediaPreferences() {
    PreferencesDialog dlg(this);
    dlg.setCurrentPage(4); // Media page index
    connect(&dlg, &PreferencesDialog::preferencesChanged, this, [this]() {
        updateWidgetStylesheets();
        loadKeybindings();
        applyKeybindings();
        QSettings settings("Amifiles", "Amifiles");
        
        bool horizontalSplit = settings.value("preferences/horizontal_split", false).toBool();
        if (m_actToggleHorizontalSplit) m_actToggleHorizontalSplit->setChecked(horizontalSplit);
        onToggleHorizontalSplit(horizontalSplit);
        
        bool toolbarVisible = settings.value("drives/toolbar_visible", true).toBool();
        if (m_actToggleDrivesToolbar) m_actToggleDrivesToolbar->setChecked(toolbarVisible);
        if (m_tbDrives) m_tbDrives->setVisible(toolbarVisible);
        
        bool menuDrivesVisible = settings.value("drives/menu_visible", true).toBool();
        if (m_menuDrives && m_menuDrives->menuAction()) {
            m_menuDrives->menuAction()->setVisible(menuDrivesVisible);
        }
        
        bool previewMuted = settings.value("preview/muted", false).toBool();
        if (m_actMutePreview) m_actMutePreview->setChecked(previewMuted);
        if (m_previewPanel) {
            m_previewPanel->setMuted(previewMuted);
            m_previewPanel->setSpectrumVisualizerVisible(settings.value("preview/show_spectrum_visualizer", true).toBool());
            m_previewPanel->loadPreferences();
        }
        setBuiltinPlayerDoubleclickActive(settings.value("preferences/builtin_player_doubleclick", false).toBool());
        
        bool casingOverlays = settings.value("preferences/casing_overlays", true).toBool();
        if (m_actToggleCasingOverlays) m_actToggleCasingOverlays->setChecked(casingOverlays);
        onToggleCasingOverlays(casingOverlays);

        bool showHidden = settings.value("preferences/show_hidden_files", false).toBool();
        if (m_actShowHiddenFiles) m_actShowHiddenFiles->setChecked(showHidden);
        
        loadFolderRules();
        refreshAllDashboards();
        loadCustomButtons();
        rebuildCustomToolBar();
        rebuildCustomMenus();
        
        for (int i = 0; i < m_leftTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
            if (p) {
                if (p->currentPath() == "smart://home") {
                    p->setPath("smart://home");
                } else {
                    p->refresh();
                }
            }
        }
        for (int i = 0; i < m_rightTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
            if (p) {
                if (p->currentPath() == "smart://home") {
                    p->setPath("smart://home");
                } else {
                    p->refresh();
                }
            }
        }
        queueAdjustSplitterSizes();
        apply5050Layouts();
        updateLayoutLockState();
    });
    dlg.exec();
}

void MainWindow::onThemeStudioAction() {
    ThemeStudioDialog dlg(this);
    dlg.exec();
    updateWidgetStylesheets();
}

void MainWindow::onCreateSmartCollectionAction() {
    SmartCollectionDialog dlg(this);
    dlg.exec();
}

#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QUrl>
#include <QMenu>

QIcon MainWindow::getFolderIcon(const QString& folderName) {
    QString nameLower = folderName.toLower();
    QString themeName;
    if (nameLower.contains("game")) {
        themeName = "applications-games";
    } else if (nameLower.contains("code") || nameLower.contains("prog") || nameLower.contains("dev") || nameLower.contains("src")) {
        themeName = "applications-development";
    } else if (nameLower.contains("music") || nameLower.contains("song") || nameLower.contains("audio")) {
        themeName = "folder-music";
    } else if (nameLower.contains("video") || nameLower.contains("movie") || nameLower.contains("film")) {
        themeName = "folder-videos";
    } else if (nameLower.contains("picture") || nameLower.contains("photo") || nameLower.contains("image")) {
        themeName = "folder-pictures";
    } else if (nameLower.contains("doc") || nameLower.contains("paper") || nameLower.contains("text")) {
        themeName = "folder-documents";
    } else if (nameLower.contains("download")) {
        themeName = "folder-download";
    }

    QIcon icon = QIcon::fromTheme(themeName);
    if (icon.isNull()) {
        QStyle* style = QApplication::style();
        if (themeName == "applications-games" || themeName == "applications-development") {
            icon = style->standardIcon(QStyle::SP_ComputerIcon);
        } else {
            icon = style->standardIcon(QStyle::SP_DirIcon);
        }
    }
    return icon;
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (QToolButton* btn = qobject_cast<QToolButton*>(watched)) {
        if (!m_toolbarEditMode) {
            if (event->type() == QEvent::MouseButtonPress) {
                QMouseEvent* me = static_cast<QMouseEvent*>(event);
                if (me->button() == Qt::RightButton) {
                    QAction* act = btn->defaultAction();
                    if (act) {
                        QString actId = act->property("id").toString();
                        QString cmd = act->property("script").toString();
                        if (act == m_actHome || act == m_actSmartHome || 
                            actId == "Home" || actId == "SmartHome" || 
                            cmd == "Home" || cmd == "SmartHome" || 
                            act->text() == "Home Directory" || act->text() == "Smart Home") {
                            
                            QMenu menu(this);
                            QAction* actSmart = menu.addAction(style()->standardIcon(QStyle::SP_ComputerIcon), "🏠 Go to Smart Home Dashboard");
                            QAction* actPhys = menu.addAction(style()->standardIcon(QStyle::SP_DirHomeIcon), "📁 Go to Physical Home Directory (/home/dave)");
                            
                            QAction* selected = menu.exec(btn->mapToGlobal(me->pos()));
                            if (selected == actSmart) {
                                if (m_activePanel) {
                                    m_activePanel->setSmartHomeEnabled(true);
                                    m_activePanel->setPath("smart://home");
                                }
                            } else if (selected == actPhys) {
                                if (m_activePanel) {
                                    m_activePanel->setPath(QDir::homePath());
                                }
                            }
                            return true; // Consume event
                        }
                    }
                }
            }
        }
        if (m_toolbarEditMode) {
            if (event->type() == QEvent::MouseButtonPress) {
                QMouseEvent* me = static_cast<QMouseEvent*>(event);
                if (me->button() == Qt::LeftButton) {
                    m_dragStartPos = me->pos();
                    return true; // Consume press to prevent standard button click behavior and track dragging
                } else if (me->button() == Qt::RightButton) {
                    QAction* act = btn->defaultAction();
                    if (act) {
                        QToolBar* tb = qobject_cast<QToolBar*>(btn->parentWidget());
                        if (tb) {
                            showToolbarItemEditMenu(tb, act, btn->mapToGlobal(me->pos()));
                            return true;
                        }
                    }
                }
            } else if (event->type() == QEvent::MouseButtonRelease) {
                QMouseEvent* me = static_cast<QMouseEvent*>(event);
                if (me->button() == Qt::LeftButton) {
                    return true; // Consume release to prevent action triggering in edit mode
                }
            } else if (event->type() == QEvent::MouseButtonDblClick) {
                QAction* act = btn->defaultAction();
                if (act) {
                    QToolBar* tb = qobject_cast<QToolBar*>(btn->parentWidget());
                    if (tb) {
                        editToolbarItem(tb, act);
                        return true;
                    }
                }
            } else if (event->type() == QEvent::MouseMove) {
                QMouseEvent* me = static_cast<QMouseEvent*>(event);
                if (me->buttons() & Qt::LeftButton) {
                    if ((me->pos() - m_dragStartPos).manhattanLength() >= QApplication::startDragDistance()) {
                        QAction* act = btn->defaultAction();
                        if (act) {
                            QToolBar* parentTb = qobject_cast<QToolBar*>(btn->parentWidget());
                            if (parentTb) {
                                QJsonObject mimeObj;
                                mimeObj["type"] = act->property("type").toString();
                                mimeObj["id"] = act->property("id").toString();
                                mimeObj["name"] = act->property("name").toString();
                                mimeObj["icon"] = act->property("icon").toString();
                                mimeObj["command"] = act->property("command").toString();
                                mimeObj["is_dynamic_drive"] = act->property("is_dynamic_drive").toBool();
                                mimeObj["source_toolbar_id"] = parentTb->objectName();
                                mimeObj["source_index"] = parentTb->actions().indexOf(act);

                                QDrag* drag = new QDrag(this);
                                QMimeData* mimeData = new QMimeData();
                                mimeData->setData("application/x-amifiles-toolbar-item", QJsonDocument(mimeObj).toJson());
                                drag->setMimeData(mimeData);

                                QPixmap pixmap = btn->grab();
                                drag->setPixmap(pixmap);
                                drag->setHotSpot(me->pos());

                                drag->exec(Qt::MoveAction | Qt::CopyAction);
                                return true;
                            }
                        }
                    }
                }
            }
        }
    }

    if (QToolBar* tb = qobject_cast<QToolBar*>(watched)) {
        if (m_toolbarEditMode) {
            if (event->type() == QEvent::MouseButtonPress) {
                QMouseEvent* me = static_cast<QMouseEvent*>(event);
                if (me->button() == Qt::RightButton) {
                    showToolbarContextMenu(tb, me->pos());
                    return true;
                }
            }
        }
        bool isAmifilesItem = false;
        if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove || event->type() == QEvent::Drop) {
            QDropEvent* dragEvent = static_cast<QDropEvent*>(event);
            if (dragEvent->mimeData()->hasFormat("application/x-amifiles-toolbar-item")) {
                isAmifilesItem = true;
            }
        }

        if (isAmifilesItem) {
            if (event->type() == QEvent::DragEnter) {
                QDragEnterEvent* de = static_cast<QDragEnterEvent*>(event);
                de->acceptProposedAction();
                return true;
            } else if (event->type() == QEvent::DragMove) {
                QDragMoveEvent* dm = static_cast<QDragMoveEvent*>(event);
                dm->acceptProposedAction();
                return true;
            } else if (event->type() == QEvent::Drop) {
                QDropEvent* de = static_cast<QDropEvent*>(event);
                QByteArray bytes = de->mimeData()->data("application/x-amifiles-toolbar-item");
                QJsonObject mimeObj = QJsonDocument::fromJson(bytes).object();
                
                QString type = mimeObj["type"].toString();
                QString actId = mimeObj["id"].toString();
                QString name = mimeObj["name"].toString();
                QString icon = mimeObj["icon"].toString();
                QString command = mimeObj["command"].toString();
                bool isDynamicDrive = mimeObj["is_dynamic_drive"].toBool();
                QString sourceTbId = mimeObj["source_toolbar_id"].toString();
                int sourceIdx = mimeObj["source_index"].toInt();

                QString targetTbId = tb->objectName();
                QAction* actionAtPos = tb->actionAt(de->position().toPoint());
                int targetIdx = actionAtPos ? tb->actions().indexOf(actionAtPos) : tb->actions().size();

                handleToolbarDrop(sourceTbId, sourceIdx, targetTbId, targetIdx, type, actId, name, icon, command, isDynamicDrive);
                
                de->acceptProposedAction();
                return true;
            }
        }

        if (event->type() == QEvent::Move) {
            if (QApplication::mouseButtons() & Qt::LeftButton) {
                QToolTip::showText(QCursor::pos(), QString("Toolbar: %1").arg(tb->windowTitle()), tb);
            }
        }
        if (event->type() == QEvent::MouseButtonRelease) {
            QToolTip::hideText();
        }
    }

    if (watched == m_menuFavorites) {
        if (event->type() == QEvent::MouseButtonRelease) {
            QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->button() == Qt::RightButton) {
                QAction* action = m_menuFavorites->actionAt(mouseEvent->pos());
                if (action) {
                    QString path = action->data().toString();
                    if (!path.isEmpty()) {
                        QMessageBox::StandardButton reply = QMessageBox::question(
                            this, "Remove Favorite",
                            QString("Are you sure you want to remove '%1' from Favorites?").arg(QDir::toNativeSeparators(path)),
                            QMessageBox::Yes | QMessageBox::No
                        );
                        if (reply == QMessageBox::Yes) {
                            FavoritesManager::instance().removeFavorite(path);
                            m_menuFavorites->close();
                        }
                        return true;
                    }
                }
            }
        }
    }

    if (watched == m_tbDrives) {
        if (event->type() == QEvent::DragEnter) {
            QDragEnterEvent* dragEvent = static_cast<QDragEnterEvent*>(event);
            if (dragEvent->mimeData()->hasUrls()) {
                dragEvent->acceptProposedAction();
                return true;
            }
        } else if (event->type() == QEvent::DragMove) {
            QDragMoveEvent* dragMoveEvent = static_cast<QDragMoveEvent*>(event);
            dragMoveEvent->acceptProposedAction();
            return true;
        } else if (event->type() == QEvent::Drop) {
            QDropEvent* dropEvent = static_cast<QDropEvent*>(event);
            QList<QUrl> urls = dropEvent->mimeData()->urls();
            bool addedAny = false;
            for (const QUrl& url : urls) {
                QString localPath = url.toLocalFile();
                if (!localPath.isEmpty() && QFileInfo(localPath).isDir()) {
                    QString name = QFileInfo(localPath).fileName();
                    if (name.isEmpty()) name = localPath;
                    
                    QSettings settings("Amifiles", "Amifiles");
                    settings.setValue("DrivesShortcuts/" + name, localPath);
                    addedAny = true;
                }
            }
            if (addedAny) {
                updateDrivesList();
            }
            dropEvent->acceptProposedAction();
            return true;
        }
    } else if (watched == m_customToolBar) {
        if (event->type() == QEvent::DragEnter) {
            QDragEnterEvent* dragEvent = static_cast<QDragEnterEvent*>(event);
            if (dragEvent->mimeData()->hasUrls()) {
                dragEvent->acceptProposedAction();
                return true;
            }
        } else if (event->type() == QEvent::DragMove) {
            QDragMoveEvent* dragMoveEvent = static_cast<QDragMoveEvent*>(event);
            dragMoveEvent->acceptProposedAction();
            return true;
        } else if (event->type() == QEvent::Drop) {
            QDropEvent* dropEvent = static_cast<QDropEvent*>(event);
            QList<QUrl> urls = dropEvent->mimeData()->urls();
            bool addedAny = false;
            for (const QUrl& url : urls) {
                QString localPath = url.toLocalFile();
                if (!localPath.isEmpty()) {
                    QString name = QFileInfo(localPath).fileName();
                    if (name.isEmpty()) name = localPath;
                    
                    QString script;
                    QString iconStr;
                    if (QFileInfo(localPath).isDir()) {
                        script = "@internal:Go " + localPath;
                        QString folderLower = name.toLower();
                        QString themeName = "folder";
                        if (folderLower.contains("game")) themeName = "applications-games";
                        else if (folderLower.contains("code") || folderLower.contains("prog") || folderLower.contains("dev") || folderLower.contains("src")) themeName = "applications-development";
                        else if (folderLower.contains("music") || folderLower.contains("song") || folderLower.contains("audio")) themeName = "folder-music";
                        else if (folderLower.contains("video") || folderLower.contains("movie") || folderLower.contains("film")) themeName = "folder-videos";
                        else if (folderLower.contains("picture") || folderLower.contains("photo") || folderLower.contains("image")) themeName = "folder-pictures";
                        else if (folderLower.contains("doc") || folderLower.contains("paper") || folderLower.contains("text")) themeName = "folder-documents";
                        else if (folderLower.contains("download")) themeName = "folder-download";
                        
                        iconStr = "theme:" + themeName;
                    } else {
                        script = localPath;
                        iconStr = "theme:system-run";
                    }
                    
                    m_customButtons.append(CustomButton{name, script, iconStr});
                    addedAny = true;
                }
            }
            if (addedAny) {
                saveCustomButtons();
                rebuildCustomToolBar();
            }
            dropEvent->acceptProposedAction();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::onDrivesToolbarContextMenu(const QPoint& pos) {
    if (m_toolbarEditMode) return;
    QAction* act = m_tbDrives->actionAt(pos);
    if (!act) return;

    QString path = act->property("path").toString();
    QString label = act->property("name").toString();
    if (label.isEmpty()) label = act->text();

    QMenu menu(this);
    QStyle* style = QApplication::style();

    bool canUnmount = false;
    bool isIso = false;
    bool isVhd = false;
    QString isoFile;
    QString vhdFile;
    QString cleanPath = QDir::cleanPath(path);
    if (cleanPath.endsWith("/")) cleanPath.chop(1);

    if (!cleanPath.isEmpty() && cleanPath != "/" && cleanPath != QDir::homePath()) {
        if (cleanPath.startsWith("/media/") || cleanPath.startsWith("/mnt/") || cleanPath.startsWith("/run/media/")) {
            canUnmount = true;
        }
        if (cleanPath.startsWith("/run/user/") && cleanPath.contains("/gvfs/")) {
            canUnmount = true;
        }
        if (cleanPath.contains("CloudMounts") || cleanPath.startsWith(QDir::homePath() + "/CloudMounts")) {
            canUnmount = true;
        }
        QList<ActiveMount> activeMounts = RemoteMountManager::getActiveMounts();
        for (const auto& am : activeMounts) {
            QString cleanAm = QDir::cleanPath(am.path);
            if (cleanAm.endsWith("/")) cleanAm.chop(1);
            if (cleanAm == cleanPath) {
                canUnmount = true;
                if (am.type.startsWith("ISO|")) {
                    isIso = true;
                    QStringList parts = am.type.split('|');
                    if (parts.size() >= 3) {
                        isoFile = parts[2];
                    }
                } else if (am.type.startsWith("VHD_GUEST|") || am.type.startsWith("VHD_LOOP|")) {
                    isVhd = true;
                    QStringList parts = am.type.split('|');
                    if (parts.size() >= 2) {
                        vhdFile = (parts.size() == 2) ? parts[1] : parts[2];
                    }
                }
                break;
            }
        }
    }

    QAction* actRemove = nullptr;
    QAction* actUnmount = nullptr;
    QAction* actEject = nullptr;

    if (canUnmount) {
        actUnmount = menu.addAction(style->standardIcon(QStyle::SP_MediaStop), "Unmount Drive");
        actEject = menu.addAction(style->standardIcon(QStyle::SP_DriveCDIcon), "Eject / Power Off Drive");
        menu.addSeparator();
    }

    QString shortcutLabel = act->data().toString();
    if (!shortcutLabel.isEmpty()) {
        actRemove = menu.addAction(QIcon::fromTheme("edit-delete"), QString("Remove Shortcut '%1'").arg(shortcutLabel));
    }

    if (menu.isEmpty()) return;

    QAction* selected = menu.exec(m_tbDrives->mapToGlobal(pos));
    if (!selected) return;

    if (selected == actRemove) {
        QSettings settings("Amifiles", "Amifiles");
        settings.remove("DrivesShortcuts/" + shortcutLabel);
        updateDrivesList();
    } else if (selected == actUnmount || selected == actEject) {
        bool ejectMode = (selected == actEject);
        QString errorMsg;
        bool success = false;

        // Navigate panels away from the path if they are currently displaying it, to prevent 'device busy' blocks
        QString cleanPath = QDir::cleanPath(path);
        if (cleanPath.endsWith("/")) cleanPath.chop(1);

        FilePanel* lp = leftPanel();
        FilePanel* rp = rightPanel();
        if (lp) {
            QString lpPath = QDir::cleanPath(lp->currentPath());
            if (lpPath.endsWith("/")) lpPath.chop(1);
            if (lpPath == cleanPath || lpPath.startsWith(cleanPath + "/", Qt::CaseInsensitive)) {
                lp->setPath(QDir::homePath());
            }
        }
        if (rp) {
            QString rpPath = QDir::cleanPath(rp->currentPath());
            if (rpPath.endsWith("/")) rpPath.chop(1);
            if (rpPath == cleanPath || rpPath.startsWith(cleanPath + "/", Qt::CaseInsensitive)) {
                rp->setPath(QDir::homePath());
            }
        }
        QCoreApplication::processEvents();

        if (isIso) {
            success = RemoteMountManager::unmountIso(isoFile, errorMsg);
        } else if (isVhd) {
            success = RemoteMountManager::unmountVhd(vhdFile, errorMsg);
        } else {
            QString devicePath;
            QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
            QString fsType;
            for (const QStorageInfo& vol : volumes) {
                if (vol.rootPath() == path) {
                    devicePath = vol.device();
                    fsType = vol.fileSystemType().toLower();
                    break;
                }
            }

            if (!devicePath.isEmpty()) {
                QProcess unmountProc;
                unmountProc.start("udisksctl", {"unmount", "-b", devicePath});
                if (unmountProc.waitForFinished() && unmountProc.exitCode() == 0) {
                    success = true;
                } else {
                    QProcess fallback;
                    fallback.start("umount", {path});
                    if (fallback.waitForFinished() && fallback.exitCode() == 0) {
                        success = true;
                    } else {
                        errorMsg = unmountProc.readAllStandardError();
                        if (errorMsg.isEmpty()) errorMsg = "udisksctl unmount failed.";
                    }
                }
            } else {
                QProcess proc;
                if (path.startsWith("/run/user/") && path.contains("/gvfs/")) {
                    proc.start("gio", {"mount", "-u", "-f", path});
                } else {
                    proc.start("fusermount", {"-u", "-z", path});
                }
                if (proc.waitForFinished() && proc.exitCode() == 0) {
                    success = true;
                } else {
                    QProcess fallback;
                    if (path.startsWith("/run/user/") && path.contains("/gvfs/")) {
                        fallback.start("gio", {"mount", "-u", path});
                    } else {
                        fallback.start("fusermount", {"-u", path});
                    }
                    if (fallback.waitForFinished() && fallback.exitCode() == 0) {
                        success = true;
                    } else {
                        QProcess fallbackUmount;
                        fallbackUmount.start("umount", {"-l", path});
                        if (fallbackUmount.waitForFinished() && fallbackUmount.exitCode() == 0) {
                            success = true;
                        } else {
                            errorMsg = "gio mount -u -f / fusermount -u -z / umount -l failed.";
                        }
                    }
                }
            }

            if (success) {
                RemoteMountManager::removeActiveMount(path);

                if (ejectMode && !devicePath.isEmpty()) {
                    if (fsType == "iso9660" || fsType == "udf" || devicePath.startsWith("/dev/sr")) {
                        QProcess::execute("eject", {devicePath});
                    } else if (devicePath.startsWith("/dev/sd")) {
                        QString parentDev = devicePath;
                        if (!parentDev.isEmpty() && parentDev.at(parentDev.length() - 1).isDigit()) {
                            parentDev.chop(1);
                        }
                        QProcess::execute("udisksctl", {"power-off", "-b", parentDev});
                    }
                }
            }
        }

        if (success) {
            QMessageBox::information(this, "Drive Action", ejectMode ? "Drive successfully unmounted and ejected." : "Drive successfully unmounted.");
            updateDrivesList();
            if (leftPanel()) leftPanel()->refresh();
            if (rightPanel()) rightPanel()->refresh();
        } else {
            QMessageBox::critical(this, "Drive Action Error", QString("Failed to process drive action:\n%1").arg(errorMsg));
        }
    }
}

#include "custommenueditordialog.h"
#include <QWidgetAction>

// Helper function to build custom menu sub-items recursively
void MainWindow::buildMenuTree(QMenu* menu, const QJsonArray& itemsArray) {
    for (int i = 0; i < itemsArray.size(); ++i) {
        QJsonObject obj = itemsArray[i].toObject();
        QString type = obj["type"].toString();
        
        if (type == "separator") {
            menu->addSeparator();
        } else if (type == "menu") {
            QString title = obj["title"].toString();
            QMenu* sub = menu->addMenu(title);
            
            QString iconPath = obj["icon"].toString();
            if (!iconPath.isEmpty()) {
                QIcon icon;
                if (QFileInfo(iconPath).exists()) icon = QIcon(iconPath);
                else icon = QIcon::fromTheme(iconPath);
                if (!icon.isNull()) sub->setIcon(icon);
            }
            
            buildMenuTree(sub, obj["children"].toArray());
        } else if (type == "action") {
            QString title = obj["title"].toString();
            QString command = obj["command"].toString();
            QString iconPath = obj["icon"].toString();
            QString colorStr = obj["color"].toString();
            QString mode = obj["mode"].toString("Normal");
            
            QIcon icon;
            if (!iconPath.isEmpty()) {
                if (QFileInfo(iconPath).exists()) icon = QIcon(iconPath);
                else icon = QIcon::fromTheme(iconPath);
            }
            
            QWidgetAction* act = new QWidgetAction(menu);
            CustomMenuActionWidget* w = new CustomMenuActionWidget(icon, title, colorStr, mode, menu);
            act->setDefaultWidget(w);
            
            QObject::connect(w, &CustomMenuActionWidget::clicked, this, [this, act, command, menu]() {
                // Close parent menus recursively
                QMenu* p = menu;
                while (p) {
                    p->close();
                    p = qobject_cast<QMenu*>(p->parentWidget());
                }
                executeCustomCommand(command);
            });
            menu->addAction(act);
        }
    }
}

void MainWindow::rebuildCustomMenus() {
    for (QMenu* menu : m_customMenus) {
        menuBar()->removeAction(menu->menuAction());
        delete menu;
    }
    m_customMenus.clear();

    QSettings settings("Amifiles", "Amifiles");
    QString jsonStr = settings.value("custom_menus_v2").toString();
    QJsonArray arr;
    
    if (jsonStr.isEmpty()) {
        arr = getDefaultCustomMenus();
    } else {
        QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
        arr = doc.array();
    }

    QAction* helpAction = nullptr;
    if (m_menuHelp) helpAction = m_menuHelp->menuAction();

    for (int i = 0; i < arr.size(); ++i) {
        QJsonObject obj = arr[i].toObject();
        QString type = obj["type"].toString();
        if (type != "menu") continue;
        
        QString title = obj["title"].toString();
        QMenu* customMenu = new QMenu(title, this);
        customMenu->setStyleSheet(
            "QMenu { background-color: #1e1e2e; color: #cdd6f4; border: 1px solid #45475a; }"
            "QMenu::item:selected { background-color: #313244; color: #f5c2e7; }"
        );

        buildMenuTree(customMenu, obj["children"].toArray());

        if (helpAction) {
            menuBar()->insertMenu(helpAction, customMenu);
        } else {
            menuBar()->addMenu(customMenu);
        }
        m_customMenus.append(customMenu);
    }
}

void MainWindow::onConfigureCustomMenus() {
    CustomMenuEditorDialog dlg("custom_menus_v2", this);
    if (dlg.exec() == QDialog::Accepted) {
        rebuildCustomMenus();
    }
}

void MainWindow::onConfigureContextMenu() {
    CustomMenuEditorDialog dlg("custom_context_menu_v4", this);
    dlg.exec();
}

void MainWindow::executeCustomCommand(const QString& commandOrPath) {
    if (commandOrPath.isEmpty()) return;

    QString script = commandOrPath.trimmed();

    QString resolvedPath = script;
    if (resolvedPath.startsWith("~")) {
        resolvedPath = QDir::home().filePath(resolvedPath.mid(1));
    }
    if (QFileInfo(resolvedPath).isDir()) {
        if (m_activePanel) {
            m_activePanel->setPath(resolvedPath);
        }
        return;
    }

    if (script.startsWith("@internal:") || script.contains(";") || script.contains("&&")) {
        executeInternalCommand(script);
        return;
    }

    QString activeDir = m_activePanel ? m_activePanel->currentPath() : QDir::homePath();
    FilePanel* destPanel = (m_activePanel == leftPanel()) ? rightPanel() : leftPanel();
    QString destDir = destPanel ? destPanel->currentPath() : QDir::homePath();
    
    QStringList curSelected = m_activePanel ? m_activePanel->selectedPaths() : QStringList();
    QString firstSelected = curSelected.isEmpty() ? "" : curSelected.first();
    QString firstSelectedName = firstSelected.isEmpty() ? "" : QFileInfo(firstSelected).fileName();
    
    auto shellQuote = [](QString val) {
        val.replace('\'', "'\\''");
        return "'" + val + "'";
    };

    QStringList quotedFiles;
    QStringList quotedNames;
    for (const QString& path : curSelected) {
        quotedFiles.append(shellQuote(path));
        quotedNames.append(shellQuote(QFileInfo(path).fileName()));
    }

    script.replace("\"{file}\"", firstSelected.isEmpty() ? "''" : shellQuote(firstSelected));
    script.replace("{file}", firstSelected.isEmpty() ? "''" : shellQuote(firstSelected));
    script.replace("{files}", quotedFiles.join(" "));
    script.replace("\"{name}\"", firstSelectedName.isEmpty() ? "''" : shellQuote(firstSelectedName));
    script.replace("{name}", firstSelectedName.isEmpty() ? "''" : shellQuote(firstSelectedName));
    script.replace("{names}", quotedNames.join(" "));
    script.replace("\"{dir}\"", shellQuote(activeDir));
    script.replace("{dir}", shellQuote(activeDir));
    script.replace("\"{dest}\"", shellQuote(destDir));
    script.replace("{dest}", shellQuote(destDir));
    
    QProcess::startDetached("/bin/bash", QStringList() << "-c" << script);
}

void MainWindow::executeInternalCommand(const QString& script) {
    QString trimmed = script.trimmed();
    if (trimmed.isEmpty()) return;

    if (trimmed.contains(";") || trimmed.contains("&&")) {
        QStringList parts = trimmed.split(QRegularExpression(";|&&"), Qt::SkipEmptyParts);
        for (const QString& part : parts) {
            executeInternalCommand(part.trimmed());
        }
        return;
    }

    QString cmd = trimmed;
    if (cmd.startsWith("@internal:")) {
        cmd = cmd.mid(10).trimmed();
    }

    if (cmd == "Copy") {
            onCopyToSiblingAction();
        } else if (cmd == "Move") {
            onMoveToSiblingAction();
        } else if (cmd == "CreateSymlink") {
            if (m_activePanel) m_activePanel->onCreateSymlinkInSiblingPane();
        } else if (cmd == "Cut") {
            onCutAction();
        } else if (cmd == "Paste") {
            onPasteAction();
        } else if (cmd == "Delete") {
            onDeleteAction();
        } else if (cmd == "Rename") {
            onRenameAction();
        } else if (cmd == "NewFolder") {
            onNewFolderAction();
        } else if (cmd == "Refresh") {
            onRefreshAction();
        } else if (cmd == "ToggleDualPane") {
            if (m_actToggleDualPane) m_actToggleDualPane->trigger();
        } else if (cmd == "TogglePreview") {
            if (m_actTogglePreview) m_actTogglePreview->trigger();
        } else if (cmd == "ToggleFlatView") {
            if (m_actToggleFlatView) m_actToggleFlatView->trigger();
        } else if (cmd == "CompareSync" || cmd == "FolderDiff") {
            onCompareSyncAction();
        } else if (cmd == "CompareFiles") {
            if (m_activePanel) {
                QStringList sel = m_activePanel->selectedPaths();
                if (sel.size() >= 2) {
                    FileDiffDialog dlg(sel[0], sel[1], this);
                    dlg.exec();
                } else {
                    FilePanel* sibling = (m_activePanel == leftPanel()) ? rightPanel() : leftPanel();
                    if (sibling && !sel.isEmpty()) {
                        QString p1 = sel.first();
                        QString p2 = sibling->selectedPaths().isEmpty() ? "" : sibling->selectedPaths().first();
                        if (!p2.isEmpty()) {
                            FileDiffDialog dlg(p1, p2, this);
                            dlg.exec();
                        } else {
                            QMessageBox::information(this, "Compare Files", "Please select two files in active pane, or one file in each pane to compare.");
                        }
                    } else {
                        QMessageBox::information(this, "Compare Files", "Please select two files to compare.");
                    }
                }
            }
        } else if (cmd == "AutoTidyFolder" || cmd == "AutoTidy") {
            if (m_activePanel) {
                QString currentDir = m_activePanel->currentPath();
                int count = AutoOrganizerDialog::autoTidyDirectory(currentDir);
                m_activePanel->refresh();
                statusBar()->showMessage(QString("Auto-Tidy Complete: Organized %1 files in '%2'.").arg(count).arg(QFileInfo(currentDir).fileName()), 5000);
            }
        } else if (cmd == "AutoTidyDownloads") {
            QString downloadsPath = QDir::homePath() + "/Downloads";
            int count = AutoOrganizerDialog::autoTidyDirectory(downloadsPath);
            if (m_activePanel && m_activePanel->currentPath() == downloadsPath) {
                m_activePanel->refresh();
            }
            statusBar()->showMessage(QString("Auto-Tidy Complete: Organized %1 files in Downloads.").arg(count), 5000);
        } else if (cmd == "SyncPanes" || cmd == "SyncFolder") {
            if (leftPanel() && rightPanel()) {
                FolderSyncDialog dlg(leftPanel()->currentPath(), rightPanel()->currentPath(), this);
                dlg.exec();
                if (leftPanel()) leftPanel()->refresh();
                if (rightPanel()) rightPanel()->refresh();
            }
        } else if (cmd == "TouchFiles" || cmd == "BatchTouch") {
            if (m_activePanel) {
                QStringList selected = m_activePanel->selectedPaths();
                if (selected.isEmpty()) selected << m_activePanel->currentPath();
                BatchTouchDialog dlg(selected, this);
                dlg.exec();
                m_activePanel->refresh();
            }
        } else if (cmd == "ToggleInspector" || cmd == "ToggleInspectorSidebar" || cmd == "Inspector" || cmd == "app.file_inspector") {
            QSettings settings("Amifiles", "Amifiles");
            bool integrateTabs = settings.value("preview/integrate_inspector_tabs", true).toBool();
            if (integrateTabs && m_previewPanel) {
                if (m_inspectorDock) m_inspectorDock->hide();
                if (m_actTogglePreview && !m_actTogglePreview->isChecked()) {
                    m_actTogglePreview->setChecked(true);
                }
                if (m_previewDock) {
                    m_previewDock->setVisible(true);
                    m_previewDock->show();
                    m_previewDock->raise();
                }
                m_previewPanel->switchToInspectorTab();
            } else if (m_inspectorDock) {
                m_inspectorDock->setVisible(true);
                m_inspectorDock->show();
                m_inspectorDock->raise();
                if (m_activePanel && m_inspectorSidebar) {
                    QStringList selected = m_activePanel->selectedPaths();
                    QString path = selected.isEmpty() ? m_activePanel->currentPath() : selected.first();
                    m_inspectorSidebar->inspectFile(path);
                }
            }
        } else if (cmd == "SplitFile") {
            if (m_activePanel) {
                QStringList selected = m_activePanel->selectedPaths();
                if (!selected.isEmpty()) {
                    FileSplitterDialog dlg(selected.first(), FileSplitterDialog::Split, this);
                    dlg.exec();
                    m_activePanel->refresh();
                }
            }
        } else if (cmd == "JoinFiles" || cmd == "JoinFile") {
            if (m_activePanel) {
                QStringList selected = m_activePanel->selectedPaths();
                if (!selected.isEmpty()) {
                    FileSplitterDialog dlg(selected.first(), FileSplitterDialog::Join, this);
                    dlg.exec();
                    m_activePanel->refresh();
                }
            }
        } else if (cmd == "AuditFolderIntegrity" || cmd == "AuditIntegrity" || cmd == "app.audit_integrity") {
            onAuditFolderIntegrity();
        } else if (cmd == "GenerateFolderIntegrity" || cmd == "GenerateIntegrity" || cmd == "app.generate_integrity") {
            onGenerateFolderIntegrity();
        } else if (cmd == "FileHistory" || cmd == "app.file_history") {
            onShowFileHistory();
        } else if (cmd == "FileAssociations" || cmd == "app.file_associations") {
            onFileAssociationsAction();
        } else if (cmd == "DuplicateFinder") {
            onDuplicateFinderAction();
        } else if (cmd == "SpaceAnalyzer") {
            onSpaceAnalyzerAction();
        } else if (cmd == "SmartHome") {
            if (m_activePanel) {
                m_activePanel->setSmartHomeEnabled(true);
                m_activePanel->setPath("smart://home");
            }
        } else if (cmd == "BulkRename") {
            onBulkRenameAction();
        } else if (cmd == "SyncScheduler") {
            onConfigureBackupSchedule();
        } else if (cmd == "ChecksumTool") {
            onCalculateChecksum();
        } else if (cmd == "CloudMount") {
            onCloudMount();
        } else if (cmd == "Shred") {
            onSecureShred();
        } else if (cmd == "LockFolder") {
            if (m_activePanel) m_activePanel->lockSelectedFolderRecursive(true);
        } else if (cmd == "UnlockFolder") {
            if (m_activePanel) m_activePanel->lockSelectedFolderRecursive(false);
        } else if (cmd == "ToggleWatched") {
            if (m_activePanel) {
                QStringList selected = m_activePanel->selectedPaths();
                for (const QString& path : selected) {
                    m_activePanel->toggleWatchStatus(path);
                }
            }
        } else if (cmd == "MediaInfoSheet") {
            if (m_activePanel) {
                QStringList selected = m_activePanel->selectedPaths();
                if (!selected.isEmpty()) {
                    m_activePanel->showInfoSheet(selected.first());
                }
            }
        } else if (cmd == "ScrapeVideoMetadata") {
            if (m_activePanel) {
                m_activePanel->scrapeVideoMetadata();
            }
        } else if (cmd == "FetchAlbumMetadata") {
            if (m_activePanel) {
                m_activePanel->editAudioTags(true);
            }
        } else if (cmd == "ApplyDvdCasing") {
            if (m_activePanel) {
                m_activePanel->applyDvdCasing();
            }
        } else if (cmd == "ApplyBluRayCasing") {
            if (m_activePanel) {
                m_activePanel->applyBluRayCasing();
            }
        } else if (cmd == "PlayCollection") {
            if (m_activePanel) {
                m_activePanel->playCollection();
            }
        } else if (cmd == "PlayerPlayPause") {
            if (m_previewPanel) {
                m_previewPanel->onPlayPause();
            }
        } else if (cmd == "PlayerNext") {
            if (m_previewPanel) {
                m_previewPanel->onNextTrack();
            }
        } else if (cmd == "PlayerPrev") {
            if (m_previewPanel) {
                m_previewPanel->onPrevTrack();
            }
        } else if (cmd == "PlayerMute") {
            if (m_previewPanel) {
                m_previewPanel->setMuted(!m_previewPanel->isMuted());
            }
        } else if (cmd == "OpenTerminal") {
            if (m_actToggleConsole) {
                m_actToggleConsole->setChecked(true);
            }
            if (m_bottomTabWidget && m_terminalPanel) {
                m_bottomTabWidget->setCurrentWidget(m_terminalPanel);
            }
        } else if (cmd == "OpenCommandPalette") {
            onCommandPaletteAction();
        } else if (cmd == "EditAudioTags") {
            if (m_activePanel) {
                m_activePanel->editAudioTags(false);
            }
        } else if (cmd == "CreateArchive") {
            if (m_activePanel) {
                m_activePanel->createArchive(false);
            }
        } else if (cmd == "ExtractArchive") {
            if (m_activePanel) {
                m_activePanel->extractArchive();
            }
        } else if (cmd.startsWith("LoadTheme ")) {
            QString themeName = cmd.mid(10).trimmed();
            if ((themeName.startsWith("\"") && themeName.endsWith("\"")) ||
                (themeName.startsWith("'") && themeName.endsWith("'"))) {
                themeName = themeName.mid(1, themeName.length() - 2).trimmed();
            }
            QSettings settings("Amifiles", "Amifiles");
            settings.setValue("theme/preset", themeName);
            updateWidgetStylesheets();
        } else if (cmd.startsWith("QuickRename_")) {
            onQuickRenameAction(cmd.mid(12));
        } else if (cmd == "Home" || cmd == "GoHome") {
            if (m_activePanel) m_activePanel->setPath(QDir::homePath());
        } else if (cmd.startsWith("Go ") || cmd == "Go") {
            QString path = cmd.mid(3).trimmed();
            QString activeDir = m_activePanel ? m_activePanel->currentPath() : "";
            FilePanel* destPanel = (m_activePanel == leftPanel()) ? rightPanel() : leftPanel();
            QString destDir = destPanel ? destPanel->currentPath() : "";
            path.replace("{dest}", destDir);
            path.replace("{dir}", activeDir);
            if (m_activePanel) m_activePanel->setPath(path);
        } else if (cmd.startsWith("LoadProfile ")) {
            QString profileName = cmd.mid(12).trimmed();
            if ((profileName.startsWith("\"") && profileName.endsWith("\"")) ||
                (profileName.startsWith("'") && profileName.endsWith("'"))) {
                profileName = profileName.mid(1, profileName.length() - 2).trimmed();
            }
            FolderLayoutRule targetRule;
            bool found = false;
            for (const auto& r : m_folderRules) {
                if (r.name.trimmed().compare(profileName, Qt::CaseInsensitive) == 0) {
                    targetRule = r;
                    found = true;
                    break;
                }
            }
            if (found) {
                if (targetRule.ruleType == "Path" && !targetRule.value.isEmpty()) {
                    if (m_activePanel) {
                        m_activePanel->setPath(targetRule.value);
                    }
                }
                applyProfile(targetRule, m_activePanel);
            } else {
                QStringList available;
                for (const auto& r : m_folderRules) {
                    if (!r.name.isEmpty()) {
                        available.append("'" + r.name + "'");
                    }
                }
                statusBar()->showMessage(QString("Profile not found: '%1'. Available: %2").arg(profileName).arg(available.join(", ")), 6000);
            }
        } else if (cmd.startsWith("SaveWorkspace")) {
            saveWorkspacePreset(cmd.mid(13).trimmed());
        } else if (cmd.startsWith("LoadWorkspace")) {
            loadWorkspacePreset(cmd.mid(13).trimmed());
        } else if (cmd == "ManageWorkspaces") {
            manageWorkspacePresets();
        } else {
            statusBar()->showMessage(QString("Unknown internal command: %1").arg(cmd), 4000);
        }
}

void MainWindow::saveWorkspacePreset(const QString& name) {
    QString presetName = name.trimmed();
    if (presetName.isEmpty()) {
        bool ok = false;
        presetName = QInputDialog::getText(this, "Save Workspace Preset", "Workspace Name:", QLineEdit::Normal, "Default Workspace", &ok).trimmed();
        if (!ok || presetName.isEmpty()) return;
    }

    QStringList leftPaths;
    for (int i = 0; i < m_leftTabWidget->count(); ++i) {
        FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
        if (p) leftPaths.append(p->currentPath());
    }

    QStringList rightPaths;
    for (int i = 0; i < m_rightTabWidget->count(); ++i) {
        FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
        if (p) rightPaths.append(p->currentPath());
    }

    QSettings settings("Amifiles", "Amifiles");
    settings.beginGroup("workspaces/preset_" + presetName);
    settings.setValue("leftPaths", leftPaths);
    settings.setValue("leftActive", m_leftTabWidget->currentIndex());
    settings.setValue("rightPaths", rightPaths);
    settings.setValue("rightActive", m_rightTabWidget->currentIndex());
    settings.setValue("dualPane", m_isDualPane);
    settings.endGroup();

    QStringList presetList = settings.value("workspaces/preset_names").toStringList();
    if (!presetList.contains(presetName, Qt::CaseInsensitive)) {
        presetList.append(presetName);
        settings.setValue("workspaces/preset_names", presetList);
    }

    statusBar()->showMessage(QString("Workspace preset '%1' saved successfully.").arg(presetName), 4000);
}

void MainWindow::loadWorkspacePreset(const QString& name) {
    QSettings settings("Amifiles", "Amifiles");
    QStringList presetList = settings.value("workspaces/preset_names").toStringList();

    QString targetName = name.trimmed();
    if (targetName.isEmpty()) {
        if (presetList.isEmpty()) {
            QMessageBox::information(this, "Load Workspace", "No workspace presets found. Save one first!");
            return;
        }
        bool ok = false;
        targetName = QInputDialog::getItem(this, "Load Workspace Preset", "Select Workspace:", presetList, 0, false, &ok);
        if (!ok || targetName.isEmpty()) return;
    }

    settings.beginGroup("workspaces/preset_" + targetName);
    QStringList leftPaths = settings.value("leftPaths").toStringList();
    int leftActive = settings.value("leftActive", 0).toInt();
    QStringList rightPaths = settings.value("rightPaths").toStringList();
    int rightActive = settings.value("rightActive", 0).toInt();
    bool dual = settings.value("dualPane", true).toBool();
    settings.endGroup();

    if (leftPaths.isEmpty() && rightPaths.isEmpty()) {
        QMessageBox::warning(this, "Load Workspace", QString("Workspace '%1' has no saved tabs.").arg(targetName));
        return;
    }

    if (m_actToggleDualPane) {
        m_actToggleDualPane->setChecked(dual);
    }
    onToggleDualPane(dual);

    m_activePanel = nullptr;

    while (m_leftTabWidget->count() > 0) {
        QWidget* w = m_leftTabWidget->widget(0);
        m_leftTabWidget->removeTab(0);
        w->deleteLater();
    }
    for (const QString& p : leftPaths) {
        createTab(m_leftTabWidget, p);
    }
    if (m_leftTabWidget->count() > 0) {
        m_leftTabWidget->setCurrentIndex(qBound(0, leftActive, m_leftTabWidget->count() - 1));
    }

    while (m_rightTabWidget->count() > 0) {
        QWidget* w = m_rightTabWidget->widget(0);
        m_rightTabWidget->removeTab(0);
        w->deleteLater();
    }
    for (const QString& p : rightPaths) {
        createTab(m_rightTabWidget, p);
    }
    if (m_rightTabWidget->count() > 0) {
        m_rightTabWidget->setCurrentIndex(qBound(0, rightActive, m_rightTabWidget->count() - 1));
    }

    m_activePanel = leftPanel() ? leftPanel() : rightPanel();
    updateSiblingLinks();

    statusBar()->showMessage(QString("Loaded workspace preset '%1'.").arg(targetName), 4000);
}

void MainWindow::manageWorkspacePresets() {
    QSettings settings("Amifiles", "Amifiles");
    QStringList presetList = settings.value("workspaces/preset_names").toStringList();
    if (presetList.isEmpty()) {
        QMessageBox::information(this, "Manage Workspaces", "No workspace presets found.");
        return;
    }

    bool ok = false;
    QString targetName = QInputDialog::getItem(this, "Delete Workspace Preset", "Select Preset to Delete:", presetList, 0, false, &ok);
    if (ok && !targetName.isEmpty()) {
        presetList.removeAll(targetName);
        settings.setValue("workspaces/preset_names", presetList);
        settings.remove("workspaces/preset_" + targetName);
        statusBar()->showMessage(QString("Workspace preset '%1' deleted.").arg(targetName), 4000);
    }
}

QJsonArray MainWindow::getDefaultCustomMenus() {
    QJsonArray root;
    
    QJsonObject m1;
    m1["type"] = "menu";
    m1["title"] = "🚀 Quick Launch";
    
    QJsonArray c1;
    
    QJsonObject a1;
    a1["type"] = "action";
    a1["title"] = "Home Directory";
    a1["command"] = QDir::homePath();
    a1["icon"] = "user-home";
    a1["color"] = "#89b4fa";
    a1["mode"] = "Normal";
    c1.append(a1);

    QJsonObject aGames;
    aGames["type"] = "action";
    aGames["title"] = "🎮 Games Directory";
    aGames["command"] = QDir::homePath() + "/Games";
    aGames["icon"] = "input-gaming";
    aGames["color"] = "#f9e2af";
    aGames["mode"] = "Normal";
    c1.append(aGames);

    QJsonObject s1;
    s1["type"] = "separator";
    c1.append(s1);
    
    QJsonObject a2;
    a2["type"] = "action";
    a2["title"] = "System Monitor";
    a2["command"] = "gnome-system-monitor";
    a2["icon"] = "utilities-system-monitor";
    a2["color"] = "#a6e3a1";
    a2["mode"] = "Normal";
    c1.append(a2);

    QJsonObject subM;
    subM["type"] = "menu";
    subM["title"] = "Project Workspaces";
    QJsonArray subC;
    
    QJsonObject a3;
    a3["type"] = "action";
    a3["title"] = "Amifiles Workspace";
    a3["command"] = "/home/dave/cpp_projects/Amifiles";
    a3["icon"] = "folder-development";
    a3["color"] = "#cba6f7";
    a3["mode"] = "Normal";
    subC.append(a3);
    
    subM["children"] = subC;
    c1.append(subM);
    
    m1["children"] = c1;
    root.append(m1);
    
    return root;
}

QAction* MainWindow::findInternalAction(const QString& actId) const {
    if (actId == "Copy") return m_actCopy;
    if (actId == "Cut") return m_actCut;
    if (actId == "Paste") return m_actPaste;
    if (actId == "Delete") return m_actDelete;
    if (actId == "Rename") return m_actRename;
    if (actId == "NewFolder") return m_actNewFolder;
    if (actId == "Refresh") return m_actRefresh;
    if (actId == "ToggleDualPane") return m_actToggleDualPane;
    if (actId == "TogglePreview") return m_actTogglePreview;
    if (actId == "ToggleFlatView") return m_actToggleFlatView;
    if (actId == "CompareSync") return m_actCompareSync;
    if (actId == "DuplicateFinder") return m_actDuplicateFinder;
    if (actId == "SpaceAnalyzer") return m_actSpaceAnalyzer;
    if (actId == "SmartHome") return m_actSmartHome;
    if (actId == "Home") return m_actHome;
    return nullptr;
}

void MainWindow::rebuildToolBars() {
    // 1. Delete all existing dynamic toolbars
    for (QToolBar* tb : m_dynamicToolBars) {
        removeToolBar(tb);
        delete tb;
    }
    m_dynamicToolBars.clear();

    m_tbDrives = nullptr;
    m_customToolBar = nullptr;

    // 2. Load JSON structure from settings
    QSettings settings("Amifiles", "Amifiles");
    QString jsonStr = settings.value("custom_toolbars_v1").toString();
    QJsonArray arr;

    if (jsonStr.isEmpty()) {
        arr = ToolbarEditorDialog::getDefaultToolbarsJson();
    } else {
        QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
        arr = doc.array();
    }

    // 3. Rebuild toolbars
    for (int i = 0; i < arr.size(); ++i) {
        QJsonObject tbObj = arr[i].toObject();
        QString name = tbObj["name"].toString();
        QString id = tbObj["id"].toString();
        QString styleStr = tbObj["style"].toString("TextBesideIcon");
        bool visible = tbObj["visible"].toBool(true);

        QToolBar* tb = new QToolBar(name, this);
        tb->setObjectName(id);
        tb->setMovable(true);
        tb->setToolTip(QString("%1 (Drag to reposition)").arg(name));

        // Apply toolbar button style style
        if (styleStr == "IconOnly") tb->setToolButtonStyle(Qt::ToolButtonIconOnly);
        else if (styleStr == "TextOnly") tb->setToolButtonStyle(Qt::ToolButtonTextOnly);
        else if (styleStr == "TextBesideIcon") tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        else if (styleStr == "TextUnderIcon") tb->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);

        QJsonArray itemsArr = tbObj["items"].toArray();
        for (int j = 0; j < itemsArr.size(); ++j) {
            QJsonObject itemObj = itemsArr[j].toObject();
            QString type = itemObj["type"].toString();
            QString itemName = itemObj["name"].toString();
            QString itemIcon = itemObj["icon"].toString();

            if (type == "separator") {
                tb->addSeparator();
            } else if (type == "internal") {
                QString actId = itemObj["id"].toString();
                QAction* internalAct = findInternalAction(actId);
                if (internalAct) {
                    QAction* customAct = new QAction(tb);
                    customAct->setText(itemName.isEmpty() ? internalAct->text() : itemName);
                    
                    QIcon qicon;
                    if (!itemIcon.isEmpty()) {
                        if (itemIcon.startsWith("theme:")) qicon = QIcon::fromTheme(itemIcon.mid(6));
                        else if (QFileInfo(itemIcon).exists()) qicon = QIcon(itemIcon);
                        else qicon = QIcon::fromTheme(itemIcon);
                    } else {
                        qicon = internalAct->icon();
                    }
                    customAct->setProperty("type", "internal");
                    customAct->setProperty("id", actId);
                    customAct->setProperty("name", itemName.isEmpty() ? internalAct->text() : itemName);
                    customAct->setProperty("icon", itemIcon);
                    customAct->setIcon(qicon);
                    connect(customAct, &QAction::triggered, internalAct, &QAction::trigger);
                    tb->addAction(customAct);
                }
            } else if (type == "custom") {
                QString command = itemObj["command"].toString();
                QAction* customAct = new QAction(tb);
                customAct->setText(itemName);

                QIcon qicon;
                if (!itemIcon.isEmpty()) {
                    if (itemIcon.startsWith("theme:")) qicon = QIcon::fromTheme(itemIcon.mid(6));
                    else if (QFileInfo(itemIcon).exists()) qicon = QIcon(itemIcon);
                    else qicon = QIcon::fromTheme(itemIcon);
                } else {
                    qicon = QIcon::fromTheme("system-run");
                }
                customAct->setProperty("type", "custom");
                customAct->setProperty("name", itemName);
                customAct->setProperty("icon", itemIcon);
                customAct->setProperty("command", command);
                customAct->setIcon(qicon);
                connect(customAct, &QAction::triggered, this, [this, command]() {
                    executeCustomCommand(command);
                });
                tb->addAction(customAct);
            }
        }

        // Install drag and drop hooks
        if (id == "tb_drives" || id == "drivesToolBar") {
            m_tbDrives = tb;
            tb->setAcceptDrops(true);
            tb->installEventFilter(this);
            tb->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(tb, &QToolBar::customContextMenuRequested, this, &MainWindow::onDrivesToolbarContextMenu);
        } else if (id == "tb_custom_ops" || id.startsWith("tb_custom") || id == "customToolBar") {
            // Keep a pointer to allow drops on custom script commands toolbar
            m_customToolBar = tb;
            tb->setAcceptDrops(true);
            tb->installEventFilter(this);
            tb->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(tb, &QToolBar::customContextMenuRequested, this, &MainWindow::onCustomToolBarContextMenu);
        }

        tb->setVisible(visible);
        addToolBar(Qt::TopToolBarArea, tb);
        tb->installEventFilter(this);
        m_dynamicToolBars.append(tb);
    }

    // 4. Restore geometry/dock settings
    restoreState(settings.value("window/state").toByteArray());

    // 5. Force JSON configured visibility (as restoreState can override it)
    for (QToolBar* tb : m_dynamicToolBars) {
        QString id = tb->objectName();
        for (int i = 0; i < arr.size(); ++i) {
            QJsonObject tbObj = arr[i].toObject();
            if (tbObj["id"].toString() == id) {
                tb->setVisible(tbObj["visible"].toBool(true));
                break;
            }
        }
    }

    // Populate dynamic/drive buttons before applying edit mode styles/event filters
    updateDrivesList();
    rebuildCustomToolBar();

    // 6. Hook drag & drop edit mode buttons
    QSettings settingsObj("Amifiles", "Amifiles");
    bool editMode = settingsObj.value("preferences/toolbar_edit_mode", false).toBool();
    m_toolbarEditMode = editMode;
    for (QToolBar* tb : m_dynamicToolBars) {
        tb->setAcceptDrops(true);
        tb->installEventFilter(this);
        QList<QToolButton*> buttons = tb->findChildren<QToolButton*>();
        for (QToolButton* btn : buttons) {
            btn->installEventFilter(this);
            if (editMode) {
                btn->setStyleSheet("QToolButton { border: 1px dashed #f38ba8; background: transparent; border-radius: 4px; }");
            } else {
                btn->setStyleSheet("");
            }
        }
        if (editMode) {
            tb->setStyleSheet("QToolBar { border: 1.5px dashed #f38ba8; background-color: #1e1e2e; padding: 4px; margin: 2px; }");
        } else {
            tb->setStyleSheet("QToolBar { background-color: #11111b; border-bottom: 1px solid #313244; }");
        }
    }

    // Force fullscreen queue dock visibility to match the active panel's view mode
    onActivePanelViewModeChanged();
}

void MainWindow::onConfigureToolbars() {
    ToolbarEditorDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        rebuildToolBars();
    }
}

void MainWindow::onToggleCenterOps(bool checked) {
    if (m_tbCenterOps) {
        m_tbCenterOps->setVisible(!m_zenMode && checked && m_isDualPane);
    }
    if (!m_isApplyingFolderProfile) {
        QSettings settings("Amifiles", "Amifiles");
        settings.setValue("layout/center_ops_visible", checked);
        updateActiveRuleLayoutSetting("centerOpsVisible", checked);
    }
}

void MainWindow::onPreviewDockContextMenu(const QPoint& pos) {
    if (!m_previewDock) return;
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu { background-color: #11111b; color: #cdd6f4; border: 1px solid #313244; border-radius: 4px; padding: 4px; }"
        "QMenu::item { padding: 4px 20px 4px 20px; border-radius: 2px; }"
        "QMenu::item:selected { background-color: #313244; color: #a6e3a1; }"
    );

    QAction* actDockRight = menu.addAction("Dock to Right Side");
    QAction* actDockLeft = menu.addAction("Dock to Left Side");
    QAction* actFloat = menu.addAction("Float Window");
    QAction* actClose = menu.addAction("Hide Preview Panel");

    actFloat->setEnabled(!m_previewDock->isFloating());
    actDockRight->setEnabled(m_previewDock->isFloating() || dockWidgetArea(m_previewDock) != Qt::RightDockWidgetArea);
    actDockLeft->setEnabled(m_previewDock->isFloating() || dockWidgetArea(m_previewDock) != Qt::LeftDockWidgetArea);

    QAction* selected = menu.exec(m_previewDock->mapToGlobal(pos));
    if (selected == actDockRight) {
        m_previewDock->setFloating(false);
        addDockWidget(Qt::RightDockWidgetArea, m_previewDock);
        m_previewDock->show();
    } else if (selected == actDockLeft) {
        m_previewDock->setFloating(false);
        addDockWidget(Qt::LeftDockWidgetArea, m_previewDock);
        m_previewDock->show();
    } else if (selected == actFloat) {
        m_previewDock->setFloating(true);
    } else if (selected == actClose) {
        m_previewDock->setVisible(false);
    }
}

void MainWindow::onClonePathRequested(const QString& path) {
    FilePanel* senderPanel = qobject_cast<FilePanel*>(sender());
    if (!senderPanel) senderPanel = m_activePanel;
    if (!senderPanel) return;

    FilePanel* targetPanel = nullptr;
    if (leftPanel() == senderPanel) {
        targetPanel = rightPanel();
    } else if (rightPanel() == senderPanel) {
        targetPanel = leftPanel();
    }

    if (targetPanel) {
        targetPanel->setPath(path);
    }
}

void MainWindow::onTabPressed() {
    FilePanel* targetPanel = nullptr;
    if (m_activePanel == leftPanel()) {
        targetPanel = rightPanel();
    } else {
        targetPanel = leftPanel();
    }

    if (targetPanel) {
        targetPanel->focusActiveView();
        onPanelActivated(targetPanel);
    }
}

void MainWindow::onAutoSizeColumns() {
    FilePanel* left = leftPanel();
    FilePanel* right = rightPanel();
    if (left) left->autoSizeAllColumns();
    if (right) right->autoSizeAllColumns();
}

void MainWindow::onToggleSyncScroll(bool checked) {
    m_syncScrollEnabled = checked;
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("preferences/sync_scroll", checked);
    updateScrollSyncConnections();
}

void MainWindow::updateScrollSyncConnections() {
    if (m_leftScrollConnected && m_rightScrollConnected) {
        disconnect(m_leftScrollConnected, &QScrollBar::valueChanged, m_rightScrollConnected, &QScrollBar::setValue);
        disconnect(m_rightScrollConnected, &QScrollBar::valueChanged, m_leftScrollConnected, &QScrollBar::setValue);
        m_leftScrollConnected = nullptr;
        m_rightScrollConnected = nullptr;
    }

    if (!m_syncScrollEnabled) return;

    FilePanel* left = leftPanel();
    FilePanel* right = rightPanel();
    if (!left || !right) return;

    QScrollBar* leftScroll = left->activeVerticalScrollBar();
    QScrollBar* rightScroll = right->activeVerticalScrollBar();

    if (leftScroll && rightScroll) {
        m_leftScrollConnected = leftScroll;
        m_rightScrollConnected = rightScroll;

        rightScroll->setValue(leftScroll->value());

        connect(leftScroll, &QScrollBar::valueChanged, rightScroll, &QScrollBar::setValue);
        connect(rightScroll, &QScrollBar::valueChanged, leftScroll, &QScrollBar::setValue);
    }
}

struct TabWidgetEx : public QTabWidget {
    using QTabWidget::tabBar;
};

void MainWindow::onTabContextMenuRequested(const QPoint& pos) {
    QTabWidget* tabWidget = qobject_cast<QTabWidget*>(sender());
    if (!tabWidget) return;

    int tabIndex = static_cast<TabWidgetEx*>(tabWidget)->tabBar()->tabAt(pos);

    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu { background-color: #11111b; color: #cdd6f4; border: 1px solid #313244; border-radius: 4px; padding: 4px; }"
        "QMenu::item { padding: 4px 20px 4px 20px; border-radius: 2px; }"
        "QMenu::item:selected { background-color: #313244; color: #a6e3a1; }"
    );

    QAction* actNewTab = menu.addAction("New Tab");
    QAction* actCloseTab = nullptr;
    if (tabIndex != -1) {
        actCloseTab = menu.addAction("Close Tab");
    }
    menu.addSeparator();

    QAction* actPin = nullptr;
    QAction* actLockPath = nullptr;
    QAction* actLockSubdirs = nullptr;
    FilePanel* panel = nullptr;

    if (tabIndex != -1) {
        panel = qobject_cast<FilePanel*>(tabWidget->widget(tabIndex));
        if (panel) {
            actPin = menu.addAction("Pin Tab");
            actPin->setCheckable(true);
            actPin->setChecked(panel->isPinned());

            actLockPath = menu.addAction("Lock Path");
            actLockPath->setCheckable(true);
            actLockPath->setChecked(panel->isPathLocked());

            actLockSubdirs = menu.addAction("Lock Path with Subdirs");
            actLockSubdirs->setCheckable(true);
            actLockSubdirs->setChecked(panel->isPathLockedWithSubdirs());
            
            menu.addSeparator();
        }
    }

    QAction* actConfigure = menu.addAction("Folder Profiles & Layouts...");
    QAction* actSaveFolder = menu.addAction("Save Current Layout as Folder Profile...");

    QMenu* menuApplyProfile = menu.addMenu("Apply Profile Layout to Current Folder");
    for (const auto& r : m_folderRules) {
        if (!r.name.isEmpty()) {
            QString profileName = r.name;
            QAction* act = menuApplyProfile->addAction(profileName);
            connect(act, &QAction::triggered, this, [this, profileName]() {
                onApplyProfileToCurrentFolder(profileName);
            });
        }
    }

    QAction* actSaveDefault = menu.addAction("Save Current Layout as Default Profile");
    QAction* actLoadDefault = menu.addAction("Load Default Profile");

    QAction* selected = menu.exec(tabWidget->mapToGlobal(pos));
    if (!selected) return;

    if (selected == actNewTab) {
        QString currentPath = QDir::homePath();
        FilePanel* currentPanel = qobject_cast<FilePanel*>(tabWidget->currentWidget());
        if (currentPanel) {
            currentPath = currentPanel->currentPath();
        }
        createTab(tabWidget, currentPath);
        statusBar()->showMessage("New tab opened.", 2000);
    } else if (actCloseTab && selected == actCloseTab) {
        if (tabWidget->count() <= 1) {
            statusBar()->showMessage("Cannot close the last tab.", 3000);
        } else {
            QWidget* widget = tabWidget->widget(tabIndex);
            FilePanel* panelToClose = qobject_cast<FilePanel*>(widget);
            if (panelToClose && panelToClose->isPinned()) {
                QMessageBox::warning(this, "Pinned Tab", "This tab is pinned and cannot be closed.");
            } else {
                tabWidget->removeTab(tabIndex);
                widget->deleteLater();
                updateSiblingLinks();
                FilePanel* active = qobject_cast<FilePanel*>(tabWidget->currentWidget());
                if (active) {
                    onPanelActivated(active);
                }
            }
        }
    } else if (selected == actConfigure) {
        onConfigureFolderLayouts();
    } else if (selected == actSaveFolder) {
        onSaveFolderProfileForCurrentDir();
    } else if (selected == actSaveDefault) {
        onSaveDefaultProfile();
    } else if (selected == actLoadDefault) {
        onLoadDefaultProfile();
    } else if (panel) {
        if (selected == actPin) {
            panel->setPinned(actPin->isChecked());
            QString name = QFileInfo(panel->currentPath()).fileName();
            if (name.isEmpty()) name = panel->currentPath();
            if (panel->isPinned()) name = "📌 " + name;
            if (panel->isPathLocked()) name += " 🔒";
            else if (panel->isPathLockedWithSubdirs()) name += " 📂🔒";
            tabWidget->setTabText(tabIndex, name);
        } else if (selected == actLockPath) {
            bool lock = actLockPath->isChecked();
            panel->setPathLocked(lock);
            if (lock) {
                panel->setPathLockedWithSubdirs(false);
            }
            QString name = QFileInfo(panel->currentPath()).fileName();
            if (name.isEmpty()) name = panel->currentPath();
            if (panel->isPinned()) name = "📌 " + name;
            if (panel->isPathLocked()) name += " 🔒";
            else if (panel->isPathLockedWithSubdirs()) name += " 📂🔒";
            tabWidget->setTabText(tabIndex, name);
        } else if (selected == actLockSubdirs) {
            bool lock = actLockSubdirs->isChecked();
            panel->setPathLockedWithSubdirs(lock);
            if (lock) {
                panel->setPathLocked(false);
            }
            QString name = QFileInfo(panel->currentPath()).fileName();
            if (name.isEmpty()) name = panel->currentPath();
            if (panel->isPinned()) name = "📌 " + name;
            if (panel->isPathLocked()) name += " 🔒";
            else if (panel->isPathLockedWithSubdirs()) name += " 📂🔒";
            tabWidget->setTabText(tabIndex, name);
        }
    }
}

void MainWindow::updateWidgetStylesheets() {
    QSettings settings("Amifiles", "Amifiles");
    QString preset = settings.value("theme/preset", "Catppuccin Mocha").toString();

    if (preset == "System Theme") {
        qApp->setStyleSheet("");
        if (m_sidebarTabWidget) m_sidebarTabWidget->setStyleSheet("");
        if (m_favoritesSidebar) m_favoritesSidebar->setStyleSheet("");
        if (m_filtersSidebar) m_filtersSidebar->setStyleSheet("");
        if (m_tagsSidebar) m_tagsSidebar->setStyleSheet("");
        if (m_leftTabWidget) m_leftTabWidget->setStyleSheet("");
        if (m_rightTabWidget) m_rightTabWidget->setStyleSheet("");
        if (m_bottomTabWidget) m_bottomTabWidget->setStyleSheet("");
        if (m_tbCenterOps) m_tbCenterOps->setStyleSheet("");
        if (m_tbCenterOpsSeparator) m_tbCenterOpsSeparator->setStyleSheet("");
        if (m_tbDrives) m_tbDrives->setStyleSheet("");
    } else {
        qApp->setStyleSheet(Theme::getStylesheet());
        
        if (m_sidebarTabWidget) {
            m_sidebarTabWidget->setStyleSheet(
                "QTabWidget::pane { border: 1px solid #313244; background-color: #1e1e2e; border-radius: 6px; }"
                "QTabBar::tab { background-color: #181825; color: #a6adc8; padding: 6px 10px; border-top-left-radius: 4px; border-top-right-radius: 4px; }"
                "QTabBar::tab:selected { background-color: #313244; color: #cdd6f4; }"
            );
        }
        
        if (m_favoritesSidebar) {
            m_favoritesSidebar->setStyleSheet(
                "QListWidget { background-color: #181825; color: #cdd6f4; border: none; padding: 4px; }"
                "QListWidget::item { padding: 6px 8px; border-radius: 4px; color: #cdd6f4; }"
                "QListWidget::item:hover { background-color: #313244; color: #f5c2e7; }"
                "QListWidget::item:selected { background-color: #89b4fa; color: #11111b; font-weight: bold; }"
            );
        }
        if (m_filtersSidebar && m_favoritesSidebar) m_filtersSidebar->setStyleSheet(m_favoritesSidebar->styleSheet());
        if (m_tagsSidebar && m_favoritesSidebar) m_tagsSidebar->setStyleSheet(m_favoritesSidebar->styleSheet());
        
        if (m_leftTabWidget) {
            m_leftTabWidget->setStyleSheet(
                "QTabWidget::pane { border: 1px solid #313244; background-color: #1e1e2e; }"
                "QTabBar::tab { background-color: #181825; color: #a6adc8; border: 1px solid #313244; border-bottom: none; padding: 6px 12px; border-top-left-radius: 4px; border-top-right-radius: 4px; }"
                "QTabBar::tab:selected { background-color: #1e1e2e; color: #cdd6f4; border-color: #313244; }"
                "QTabBar::tab:hover { background-color: #313244; color: #cdd6f4; }"
            );
        }
        if (m_rightTabWidget && m_leftTabWidget) m_rightTabWidget->setStyleSheet(m_leftTabWidget->styleSheet());
        if (m_bottomTabWidget && m_leftTabWidget) m_bottomTabWidget->setStyleSheet(m_leftTabWidget->styleSheet());
        
        if (m_tbCenterOps) m_tbCenterOps->setStyleSheet("background-color: #11111b; border: 1px solid #313244; border-radius: 4px;");
        if (m_tbCenterOpsSeparator) m_tbCenterOpsSeparator->setStyleSheet("background-color: #45475a; max-height: 1px;");
        if (m_tbDrives) {
            m_tbDrives->setStyleSheet("QToolBar { background-color: #11111b; border-bottom: 1px solid #313244; }");
        }
    }

    // Update style on all active file panels
    if (m_leftTabWidget) {
        for (int i = 0; i < m_leftTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
            if (p) p->updateStyles();
        }
    }
    if (m_rightTabWidget) {
        for (int i = 0; i < m_rightTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
            if (p) p->updateStyles();
        }
    }
    updateThemeMusic();
}

void MainWindow::updateTooltips() {
    QSettings settings("Amifiles", "Amifiles");
    bool detailed = settings.value("help/detailed_tooltips", true).toBool();

    if (detailed) {
        m_actShowHelp->setToolTip("Open the interactive Help Guide (F1) containing standard/advanced guides, search tips, custom scripting parameters, and database sync manuals.");
        m_actToggleHorizontalSplit->setToolTip("Toggle layout split: checked splits panels horizontally; unchecked splits them vertically.");
        m_actToggleDualPane->setToolTip("Toggle single panel or dual-pane directory side-by-side mode. Dual pane enables fast comparison, drag & drop, and copy/move operations.");
        m_actToggleFavoritesSidebar->setToolTip("Toggle the bookmarks, filters, and tags sidebar widget. Useful for instant navigation, file category isolation, and custom tag matching.");
        m_actToggleConsole->setToolTip("Toggle the bottom panel containing the integrated interactive Terminal tab and custom command execution output shells.");
        m_actToggleCasingOverlays->setToolTip("Toggle 3D visual sleeves (CD jewel cases or DVD covers) on folders containing cover.jpg or poster.jpg artwork.");
        if (m_actCompareSync) m_actCompareSync->setToolTip("Compare active and destination panel folders by date/size and synchronize files between them bidirectionally or unidirectionally.");
        if (m_actDuplicateFinder) m_actDuplicateFinder->setToolTip("Find duplicate files recursively in any directory by matching file name, size, or cryptographic MD5/SHA256 checksum hashes.");
        if (m_actSpaceAnalyzer) m_actSpaceAnalyzer->setToolTip("Scan folder trees recursively and display disk usage statistics using a dynamic visual sunburst chart or hierarchical bar graphs.");
    } else {
        m_actShowHelp->setToolTip("Open user manual (F1)");
        m_actToggleHorizontalSplit->setToolTip("Toggle horizontal layout split");
        m_actToggleDualPane->setToolTip("Toggle Dual-Pane view");
        m_actToggleFavoritesSidebar->setToolTip("Toggle Bookmarks sidebar");
        m_actToggleConsole->setToolTip("Toggle Bottom console");
        m_actToggleCasingOverlays->setToolTip("Toggle CD/DVD cover casings");
        if (m_actCompareSync) m_actCompareSync->setToolTip("Folder Sync comparison");
        if (m_actDuplicateFinder) m_actDuplicateFinder->setToolTip("Duplicate Finder");
        if (m_actSpaceAnalyzer) m_actSpaceAnalyzer->setToolTip("Visual Folder Space Analyzer");
    }
}

void MainWindow::onToggleDetailedTooltips(bool enabled) {
    QSettings settings("Amifiles", "Amifiles");
    settings.setValue("help/detailed_tooltips", enabled);
    updateTooltips();
}

void MainWindow::setZenMode(bool enabled) {
    if (m_actToggleZenMode) {
        m_actToggleZenMode->blockSignals(true);
        m_actToggleZenMode->setChecked(enabled);
        m_actToggleZenMode->blockSignals(false);
    }
    m_zenMode = enabled;
    if (!m_isApplyingFolderProfile) {
        QSettings settings("Amifiles", "Amifiles");
        settings.setValue("preferences/zen_mode", enabled);
        QString targetRuleName = "default";
        if (m_hasActiveFolderRule) {
            targetRuleName = m_activeFolderRule.name;
        }
        for (auto& r : m_folderRules) {
            if (r.name.compare(targetRuleName, Qt::CaseInsensitive) == 0) {
                r.zenModeActive = enabled;
                r.overrideZenMode = true;
                m_activeFolderRule.zenModeActive = enabled;
                m_activeFolderRule.overrideZenMode = true;
                saveFolderRules();
                break;
            }
        }
    }

    // Hide/show main window menu bar, toolbars, center ops, bottom tabs, status bar, and sidebar
    bool menuBarVisible = !enabled;
    if (m_hasActiveFolderRule) {
        menuBarVisible = !enabled && m_activeFolderRule.overrideMenus &&
                         (m_activeFolderRule.selectedMenus.contains("Main Menu") ||
                          m_activeFolderRule.selectedMenus.contains("main_menu") ||
                          m_activeFolderRule.selectedMenus.contains("menuBar"));
    }
    if (menuBar()) menuBar()->setVisible(menuBarVisible);

    if (m_tbFile) m_tbFile->setVisible(!enabled);
    if (m_tbView) m_tbView->setVisible(!enabled);
    if (m_customToolBar) m_customToolBar->setVisible(!enabled);

    bool showDrives = !enabled && m_actToggleDrivesToolbar->isChecked();
    if (m_hasActiveFolderRule) {
        showDrives = !enabled && m_activeFolderRule.overrideToolbars &&
                     (m_activeFolderRule.selectedToolbars.contains("tb_drives") ||
                      m_activeFolderRule.selectedToolbars.contains("drivesToolBar"));
    }
    if (m_tbDrives) m_tbDrives->setVisible(showDrives);

    bool showCenterOps = !enabled && m_actToggleCenterOps->isChecked() && m_isDualPane;
    if (m_hasActiveFolderRule) {
        showCenterOps = !enabled && m_activeFolderRule.overrideToolbars &&
                        (m_activeFolderRule.selectedToolbars.contains("tb_center_ops") ||
                         m_activeFolderRule.selectedToolbars.contains("centerOpsBarWidget")) &&
                        m_isDualPane;
    }
    if (m_tbCenterOps) m_tbCenterOps->setVisible(showCenterOps);

    if (m_bottomTabWidget) m_bottomTabWidget->setVisible(!enabled && m_actToggleConsole->isChecked());
    if (m_sidebarTabWidget && m_actToggleFavoritesSidebar) {
        m_sidebarTabWidget->setVisible(!enabled && m_actToggleFavoritesSidebar->isChecked());
    }
    if (statusBar()) statusBar()->setVisible(!enabled);
    for (QToolBar* tb : m_dynamicToolBars) {
        if (tb) {
            bool shouldBeVisible = false;
            if (m_hasActiveFolderRule) {
                bool isDrives = (tb->objectName() == "tb_drives" || tb->objectName() == "drivesToolBar");
                shouldBeVisible = m_activeFolderRule.overrideToolbars &&
                                  (m_activeFolderRule.selectedToolbars.contains(tb->objectName()) ||
                                   (isDrives && (m_activeFolderRule.selectedToolbars.contains("tb_drives") || m_activeFolderRule.selectedToolbars.contains("drivesToolBar"))));
            } else {
                shouldBeVisible = isToolbarDefaultVisible(tb->objectName());
            }
            tb->setVisible(!enabled && shouldBeVisible);
        }
    }
    
    // Hide/show navigation and filter bars in all open tabs on both left and right sides
    if (m_leftTabWidget) {
        for (int i = 0; i < m_leftTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
            if (p) p->setNavigationAndFilterVisible(!enabled);
        }
    }
    if (m_rightTabWidget) {
        for (int i = 0; i < m_rightTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
            if (p) p->setNavigationAndFilterVisible(!enabled);
        }
    }
    if (m_previewPanel) {
        m_previewPanel->setZenMode(enabled);
    }
    updateThemeMusic();
}

void MainWindow::addToRecentFiles(const QString& filePath) {
    if (filePath.isEmpty()) return;
    QSettings settings("Amifiles", "Amifiles");
    QStringList recents = settings.value("dashboard/recent_files").toStringList();
    recents.removeAll(filePath);
    recents.prepend(filePath);
    while (recents.size() > 16) {
        recents.removeLast();
    }
    settings.setValue("dashboard/recent_files", recents);

    // Refresh dashboards in both left and right panes
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        if (MainWindow* mw = qobject_cast<MainWindow*>(widget)) {
            if (mw->m_leftTabWidget) {
                for (int i = 0; i < mw->m_leftTabWidget->count(); ++i) {
                    FilePanel* p = qobject_cast<FilePanel*>(mw->m_leftTabWidget->widget(i));
                    if (p) p->refreshHomeDashboard();
                }
            }
            if (mw->m_rightTabWidget) {
                for (int i = 0; i < mw->m_rightTabWidget->count(); ++i) {
                    FilePanel* p = qobject_cast<FilePanel*>(mw->m_rightTabWidget->widget(i));
                    if (p) p->refreshHomeDashboard();
                }
            }
        }
    }
}

void MainWindow::onPlayMediaBuiltin(const QStringList& filePaths) {
    if (!filePaths.isEmpty()) {
        for (const QString& path : filePaths) {
            addToRecentFiles(path);
        }
    }
    if (!m_previewPanel || filePaths.isEmpty()) return;

    bool isFullscreenMode = false;
    if (m_activePanel) {
        int vm = m_activePanel->viewModeIndex();
        isFullscreenMode = (vm == 8 || vm == 9 || vm == 10);
    }

    // Show preview panel if it is hidden
    if (!isFullscreenMode && m_actTogglePreview && !m_actTogglePreview->isChecked()) {
        m_actTogglePreview->setChecked(true);
        m_previewDockAutoShownForPlayback = true;
    }

    if (filePaths.size() == 1) {
        m_previewPanel->previewFile(filePaths.first(), {});
    } else {
        m_previewPanel->playPlaylist(filePaths);
    }
    
    // Start playback
    if (m_previewPanel->player()) {
        m_previewPanel->player()->play();
    }
    
    // Go fullscreen if preferred
    bool autoFullscreen = true;
    if (m_hasActiveFolderRule && (m_activeFolderRule.overrideFullScreenPlayer || m_activeFolderRule.name.toLower() == "default")) {
        autoFullscreen = m_activeFolderRule.fullScreenPlayerActive;
    } else {
        QSettings settings("Amifiles", "Amifiles");
        autoFullscreen = settings.value("preview/auto_fullscreen", true).toBool();
        if (isBuiltinPlayerDoubleclickActive()) {
            autoFullscreen = true;
        }
    }

    if (m_previewPanel) {
        bool currentlyFullscreen = m_previewPanel->isFullscreen();
        if (autoFullscreen && !currentlyFullscreen) {
            m_previewPanel->toggleFullscreen();
        } else if (!autoFullscreen && currentlyFullscreen) {
            m_previewPanel->toggleFullscreen();
        }
    }

    if (isFullscreenMode) {
        syncFullscreenQueue();
    }
}

void MainWindow::onPlayMediaFullscreen(const QStringList& filePaths) {
    if (!filePaths.isEmpty()) {
        for (const QString& path : filePaths) {
            addToRecentFiles(path);
        }
    }
    if (!m_previewPanel || filePaths.isEmpty()) return;
    m_previewPanel->prepareForFullscreenPlayback(filePaths);
    if (!m_previewPanel->isFullscreen()) {
        m_previewPanel->toggleFullscreen();
    }
}

void MainWindow::onPlayQueueFullscreen() {
    if (!m_previewPanel) return;
    if (!m_previewPanel->isFullscreen()) {
        m_previewPanel->toggleFullscreen();
    }
    if (m_previewPanel->player()) {
        m_previewPanel->player()->play();
    }
}

void MainWindow::onActivePanelViewModeChanged() {
    if (!m_activePanel) return;
    updateLayoutLockState();
    int vm = m_activePanel->viewModeIndex();
    bool isFullscreenMode = (vm == 8 || vm == 9 || vm == 10);
    bool isAudioMode = (vm != 7 && vm != 8 && vm != 9);

    if (m_previewPanel) {
        m_previewPanel->setPlaylistMode(isAudioMode);
    }
    
    if (isFullscreenMode) {
        if (m_actTogglePreview && m_actTogglePreview->isChecked()) {
            m_actTogglePreview->setChecked(false);
        }
        bool hasPlaylist = (m_previewPanel && !m_previewPanel->playlist().isEmpty());
        if (!m_isInitializing && hasPlaylist) {
            syncFullscreenQueue();
        }
    } else {
        if (m_hasActiveFolderRule && m_activeFolderRule.overridePreview) {
            if (m_actTogglePreview) {
                m_actTogglePreview->setChecked(m_activeFolderRule.previewVisible);
                if (m_previewDock) m_previewDock->setVisible(m_activeFolderRule.previewVisible);
            }
        }
    }
}

void MainWindow::syncFullscreenQueue() {
    if (!m_previewPanel) return;
    QStringList playlist = m_previewPanel->playlist();
    int activeIdx = m_previewPanel->playlistIndex();
    
    if (leftPanel()) leftPanel()->syncPlaylist(playlist, activeIdx);
    if (rightPanel()) rightPanel()->syncPlaylist(playlist, activeIdx);
}

void MainWindow::onShuffleStateChanged(bool enabled) {
    QList<FilePanel*> panels;
    if (m_leftTabWidget) {
        for (int i = 0; i < m_leftTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
            if (p) panels.append(p);
        }
    }
    if (m_rightTabWidget) {
        for (int i = 0; i < m_rightTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
            if (p) panels.append(p);
        }
    }
    for (FilePanel* panel : panels) {
        panel->setShuffleState(enabled);
    }
}

void MainWindow::onRepeatStateChanged(int mode) {
    QList<FilePanel*> panels;
    if (m_leftTabWidget) {
        for (int i = 0; i < m_leftTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
            if (p) panels.append(p);
        }
    }
    if (m_rightTabWidget) {
        for (int i = 0; i < m_rightTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
            if (p) panels.append(p);
        }
    }
    for (FilePanel* panel : panels) {
        panel->setRepeatState(mode);
    }
}

void MainWindow::onQueueMediaBuiltin(const QStringList& filePaths) {
    if (!m_previewPanel || filePaths.isEmpty()) return;

    bool isFullscreenMode = false;
    if (m_activePanel) {
        int vm = m_activePanel->viewModeIndex();
        isFullscreenMode = (vm == 8 || vm == 9 || vm == 10);
    }

    if (!isFullscreenMode) {
        if (m_actTogglePreview && !m_actTogglePreview->isChecked()) {
            m_actTogglePreview->setChecked(true);
            onTogglePreview(true);
            m_previewDockAutoShownForPlayback = true;
        }
    }

    m_previewPanel->addToPlaylist(filePaths);

    if (isFullscreenMode) {
        syncFullscreenQueue();
    }
}

void MainWindow::onBackupSettings() {
    QSettings settings("Amifiles", "Amifiles");
    QString srcFile = settings.fileName();
    if (srcFile.isEmpty() || !QFile::exists(srcFile)) {
        QMessageBox::warning(this, "Backup Failed", "No settings file found to back up yet.");
        return;
    }
    
    QString destFile = QFileDialog::getSaveFileName(this, "Backup Settings", QDir::homePath() + "/Amifiles_backup.conf", "Configuration Files (*.conf);;All Files (*)");
    if (destFile.isEmpty()) return;
    
    if (QFile::exists(destFile)) {
        QFile::remove(destFile);
    }
    
    if (QFile::copy(srcFile, destFile)) {
        QMessageBox::information(this, "Backup Successful", QString("Settings successfully backed up to:\n%1").arg(destFile));
    } else {
        QMessageBox::critical(this, "Backup Failed", "Failed to copy settings file. Please check file permissions.");
    }
}

void MainWindow::onRestoreSettings() {
    QString srcFile = QFileDialog::getOpenFileName(this, "Restore Settings", QDir::homePath(), "Configuration Files (*.conf);;All Files (*)");
    if (srcFile.isEmpty()) return;
    
    QMessageBox::StandardButton reply = QMessageBox::question(
        this, "Confirm Restore", 
        "Restoring settings will overwrite your current configuration. The application will close to apply changes.\n\nAre you sure you want to proceed?",
        QMessageBox::Yes | QMessageBox::No
    );
    if (reply != QMessageBox::Yes) return;
    
    QSettings settings("Amifiles", "Amifiles");
    QString destFile = settings.fileName();
    
    settings.sync();
    
    if (QFile::exists(destFile)) {
        if (!QFile::remove(destFile)) {
            QMessageBox::critical(this, "Restore Failed", "Could not remove the existing configuration file. Please check file permissions.");
            return;
        }
    }
    
    if (QFile::copy(srcFile, destFile)) {
        QMessageBox::information(this, "Restore Successful", "Settings successfully restored. The application will now close. Please restart it to apply the changes.");
        QApplication::quit();
    } else {
        QMessageBox::critical(this, "Restore Failed", "Failed to restore settings file. Please check file permissions.");
    }
}

void MainWindow::registerDecryptedVault(const QString& decryptedPath, const QString& vaultPath, const QString& password) {
    for (const auto& v : m_activeVaults) {
        if (v.decryptedPath == decryptedPath) return;
    }

    DecryptedVault dv;
    dv.decryptedPath = decryptedPath;
    dv.vaultPath = vaultPath;
    dv.password = password;
    dv.lastActivity = QDateTime::currentDateTime();
    m_activeVaults.append(dv);

    if (!m_vaultIdleTimer) {
        m_vaultIdleTimer = new QTimer(this);
        connect(m_vaultIdleTimer, &QTimer::timeout, this, &MainWindow::checkVaultIdleTimeout);
        m_vaultIdleTimer->start(5000);
    }
    
    m_lastUserActivity = QDateTime::currentDateTime();
}

void MainWindow::resetVaultIdleTime() {
    m_lastUserActivity = QDateTime::currentDateTime();
    for (auto& v : m_activeVaults) {
        v.lastActivity = m_lastUserActivity;
    }
}

void MainWindow::checkVaultIdleTimeout() {
    if (m_activeVaults.isEmpty()) return;

    QSettings settings("Amifiles", "Amifiles");
    int timeoutSecs = settings.value("vault/auto_lock_timeout", 300).toInt();

    QDateTime now = QDateTime::currentDateTime();
    int elapsed = m_lastUserActivity.secsTo(now);

    if (elapsed >= timeoutSecs) {
        for (int i = m_activeVaults.size() - 1; i >= 0; --i) {
            lockVault(i);
        }
        m_activeVaults.clear();
        
        statusBar()->showMessage("Active secure vaults auto-locked due to inactivity.", 5000);
        if (m_activePanel) {
            m_activePanel->refresh();
        }
    }
}

void MainWindow::lockVault(int index) {
    if (index < 0 || index >= m_activeVaults.size()) return;
    DecryptedVault v = m_activeVaults[index];

    if (!QFile::exists(v.decryptedPath)) return;

    QFileInfo info(v.decryptedPath);
    QString parentDir = info.absolutePath();
    QString baseName = info.fileName();
    QString tempTar = parentDir + QString("/.vault_temp_%1.tar").arg(QRandomGenerator::global()->generate());
    QString tempVault = v.vaultPath + QString(".tmp_%1").arg(QRandomGenerator::global()->generate());

    QProcess tarProc;
    tarProc.start("tar", {"-cf", tempTar, "-C", parentDir, "--", baseName});
    bool tarOk = tarProc.waitForFinished(-1) &&
                 tarProc.exitStatus() == QProcess::NormalExit &&
                 tarProc.exitCode() == 0 &&
                 QFileInfo(tempTar).size() > 0;

    if (tarOk) {
        QProcess encProc;
        encProc.start("openssl", {"enc", "-aes-256-cbc", "-salt", "-pbkdf2", "-in", tempTar, "-out", tempVault, "-pass", "stdin"});
        if (encProc.waitForStarted(5000)) {
            encProc.write((v.password + "\n").toUtf8());
            encProc.closeWriteChannel();
        }
        bool encOk = encProc.waitForFinished(-1) &&
                     encProc.exitStatus() == QProcess::NormalExit &&
                     encProc.exitCode() == 0 &&
                     QFileInfo(tempVault).size() > 0;
        if (encOk) {
            if (QFile::exists(v.vaultPath)) {
                QFile::remove(v.vaultPath);
            }
            if (QFile::rename(tempVault, v.vaultPath)) {
                if (info.isDir()) {
                    QDir(v.decryptedPath).removeRecursively();
                } else {
                    QFile::remove(v.decryptedPath);
                }
            } else {
                QFile::remove(tempVault);
            }
        } else {
            QFile::remove(tempVault);
        }
    }

    if (QFile::exists(tempTar)) {
        QFile::remove(tempTar);
    }
}

bool MainWindow::event(QEvent* event) {
    if (event->type() == QEvent::KeyPress ||
        event->type() == QEvent::MouseButtonPress ||
        event->type() == QEvent::MouseMove) {
        resetVaultIdleTime();
    }
    return QMainWindow::event(event);
}

void MainWindow::updateThemeMusic() {
    QSettings settings("Amifiles", "Amifiles");
    bool zenActive = settings.value("preferences/zen_mode", false).toBool();
    bool shouldPlay = zenActive;

    // Check if the main player is currently playing anything. If so, suspend theme music
    if (m_previewPanel && m_previewPanel->player() && m_previewPanel->player()->playbackState() == QMediaPlayer::PlayingState) {
        shouldPlay = false;
    }

    if (!shouldPlay) {
        if (m_themePlayer && m_themePlayer->playbackState() == QMediaPlayer::PlayingState) {
            m_themePlayer->pause();
        }
        return;
    }

    // Zen Mode is active, and main player is not playing. Ensure theme music is playing/loaded
    QString preset = settings.value("theme/preset", "Catppuccin Mocha").toString();
    QStringList searchDirs = {
        QDir::homePath() + "/.config/Amifiles/themes",
        QDir::homePath() + "/.local/share/Amifiles/themes",
        QDir::homePath() + "/.config/Amifiles",
        QDir::homePath() + "/.local/share/Amifiles"
    };

    QStringList namePatterns;
    QString cleanedName = preset.toLower();
    namePatterns.append(cleanedName + ".mp3");
    namePatterns.append(cleanedName.replace(" ", "_") + ".mp3");
    namePatterns.append(cleanedName.replace(" ", "-") + ".mp3");
    namePatterns.append("theme.mp3");
    namePatterns.append("background.mp3");
    namePatterns.append("zen.mp3");

    QString foundMusicPath;
    for (const QString& dirPath : searchDirs) {
        QDir dir(dirPath);
        if (!dir.exists()) continue;
        for (const QString& pattern : namePatterns) {
            QString fullPath = dir.filePath(pattern);
            if (QFile::exists(fullPath)) {
                foundMusicPath = fullPath;
                break;
            }
        }
        if (!foundMusicPath.isEmpty()) break;
    }

    // If no matching file, stop player if running
    if (foundMusicPath.isEmpty()) {
        if (m_themePlayer) {
            m_themePlayer->stop();
        }
        return;
    }

    // Initialize player if not done already
    if (!m_themePlayer) {
        m_themePlayer = new QMediaPlayer(this);
        m_themeAudioOutput = new QAudioOutput(this);
        m_themePlayer->setAudioOutput(m_themeAudioOutput);
        m_themePlayer->setLoops(QMediaPlayer::Infinite); // Continuous looping
        m_themeAudioOutput->setVolume(0.5f); // Default theme background volume: 50%
    }

    // Only set source if it has changed or is empty
    QUrl musicUrl = QUrl::fromLocalFile(foundMusicPath);
    if (m_themePlayer->source() != musicUrl) {
        m_themePlayer->setSource(musicUrl);
    }

    if (m_themePlayer->playbackState() != QMediaPlayer::PlayingState) {
        m_themePlayer->play();
    }
}

void MainWindow::onMainPlayerStateChanged(QMediaPlayer::PlaybackState state) {
    updateMiniPlayer();
    updateThemeMusic();

    if (m_actPlaybackPlayPause) {
        m_actPlaybackPlayPause->setText(state == QMediaPlayer::PlayingState ? "Pause" : "Play / Pause");
    }
    if (m_trayMenu) {
        QList<QAction*> actions = m_trayMenu->actions();
        if (actions.size() > 2) {
            actions.at(2)->setText(state == QMediaPlayer::PlayingState ? "Pause" : "Play / Pause");
        }
    }

    QList<FilePanel*> panels;
    if (m_leftTabWidget) {
        for (int i = 0; i < m_leftTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_leftTabWidget->widget(i));
            if (p) panels.append(p);
        }
    }
    if (m_rightTabWidget) {
        for (int i = 0; i < m_rightTabWidget->count(); ++i) {
            FilePanel* p = qobject_cast<FilePanel*>(m_rightTabWidget->widget(i));
            if (p) panels.append(p);
        }
    }
    for (FilePanel* panel : panels) {
        panel->onPlaybackStateChanged(static_cast<int>(state));
    }
}

void MainWindow::showToolbarItemEditMenu(QToolBar* tb, QAction* act, const QPoint& globalPos) {
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu { background-color: #11111b; color: #cdd6f4; border: 1px solid #313244; border-radius: 4px; padding: 4px; }"
        "QMenu::item { padding: 4px 20px 4px 20px; border-radius: 2px; }"
        "QMenu::item:selected { background-color: #313244; color: #a6e3a1; }"
    );
    QAction* editAct = menu.addAction("✏️ Edit Button Icon & Label...");
    QAction* addAct = menu.addAction("➕ Add Custom Button...");
    QAction* copyAct = menu.addAction("📋 Copy Button");
    QAction* removeAct = menu.addAction("🗑️ Remove Button");

    QAction* selected = menu.exec(globalPos);
    if (selected == editAct) {
        editToolbarItem(tb, act);
    } else if (selected == addAct) {
        CustomButtonDialog dlg("", "", "", this);
        if (dlg.exec() == QDialog::Accepted) {
            QString name = dlg.buttonName();
            QString command = dlg.script();
            QString icon = dlg.iconPath();
            
            int targetIdx = tb->actions().indexOf(act);
            if (targetIdx < 0) targetIdx = tb->actions().size();
            
            handleToolbarDrop("", -1, tb->objectName(), targetIdx, "custom", "", name, icon, command, false);
        }
    } else if (selected == copyAct) {
        m_copiedToolbarItem = QJsonObject();
        m_copiedToolbarItem["type"] = act->property("type").toString();
        m_copiedToolbarItem["id"] = act->property("id").toString();
        m_copiedToolbarItem["name"] = act->property("name").toString();
        m_copiedToolbarItem["icon"] = act->property("icon").toString();
        m_copiedToolbarItem["command"] = act->property("command").toString();
        m_copiedToolbarItem["is_dynamic_drive"] = act->property("is_dynamic_drive").toBool();
    } else if (selected == removeAct) {
        removeToolbarItem(tb, act);
    }
}

void MainWindow::showToolbarContextMenu(QToolBar* tb, const QPoint& pos) {
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu { background-color: #11111b; color: #cdd6f4; border: 1px solid #313244; border-radius: 4px; padding: 4px; }"
        "QMenu::item { padding: 4px 20px 4px 20px; border-radius: 2px; }"
        "QMenu::item:selected { background-color: #313244; color: #a6e3a1; }"
    );

    QAction* addAct = menu.addAction("➕ Add Custom Button...");
    QAction* pasteAct = menu.addAction("📋 Paste Button");
    pasteAct->setEnabled(!m_copiedToolbarItem.isEmpty());

    QAction* importAct = nullptr;
    QAction* exportAct = nullptr;
    if (tb == m_customToolBar) {
        menu.addSeparator();
        importAct = menu.addAction("📥 Import Custom Buttons...");
        exportAct = menu.addAction("📤 Export Custom Buttons...");
    }

    QAction* selected = menu.exec(tb->mapToGlobal(pos));
    if (selected == addAct) {
        CustomButtonDialog dlg("", "", "", this);
        if (dlg.exec() == QDialog::Accepted) {
            QString name = dlg.buttonName();
            QString command = dlg.script();
            QString icon = dlg.iconPath();
            
            QAction* actionAtPos = tb->actionAt(pos);
            int targetIdx = actionAtPos ? tb->actions().indexOf(actionAtPos) : tb->actions().size();
            
            handleToolbarDrop("", -1, tb->objectName(), targetIdx, "custom", "", name, icon, command, false);
        }
    } else if (selected == pasteAct) {
        QAction* actionAtPos = tb->actionAt(pos);
        int targetIdx = actionAtPos ? tb->actions().indexOf(actionAtPos) : tb->actions().size();
        
        QString type = m_copiedToolbarItem["type"].toString();
        QString actId = m_copiedToolbarItem["id"].toString();
        QString name = m_copiedToolbarItem["name"].toString();
        QString icon = m_copiedToolbarItem["icon"].toString();
        QString command = m_copiedToolbarItem["command"].toString();
        bool isDynamicDrive = m_copiedToolbarItem["is_dynamic_drive"].toBool();
        
        handleToolbarDrop("", -1, tb->objectName(), targetIdx, type, actId, name, icon, command, isDynamicDrive);
    } else if (selected && selected == importAct) {
        onImportCustomButtons();
    } else if (selected && selected == exportAct) {
        onExportCustomButtons();
    }
}

void MainWindow::editToolbarItem(QToolBar* tb, QAction* act) {
    QString tbId = tb->objectName();
    QString type = act->property("type").toString();
    QString actId = act->property("id").toString();
    QString name = act->property("name").toString();
    QString icon = act->property("icon").toString();
    QString command = act->property("command").toString();
    bool isDynamicDrive = act->property("is_dynamic_drive").toBool();

    QDialog dlg(this);
    dlg.setWindowTitle("Edit Toolbar Item");
    QVBoxLayout* lay = new QVBoxLayout(&dlg);

    QHBoxLayout* layName = new QHBoxLayout();
    layName->addWidget(new QLabel("Label:", &dlg));
    QLineEdit* editName = new QLineEdit(name, &dlg);
    layName->addWidget(editName);
    lay->addLayout(layName);

    QHBoxLayout* layIcon = new QHBoxLayout();
    layIcon->addWidget(new QLabel("Icon (Theme/Path):", &dlg));
    QLineEdit* editIcon = new QLineEdit(icon, &dlg);
    layIcon->addWidget(editIcon);
    QPushButton* btnBrowse = new QPushButton("Browse...", &dlg);
    layIcon->addWidget(btnBrowse);
    lay->addLayout(layIcon);

    connect(btnBrowse, &QPushButton::clicked, this, [this, &dlg, editIcon]() {
        IconPickerDialog iconDlg(&dlg);
        if (iconDlg.exec() == QDialog::Accepted) {
            QString path = iconDlg.selectedIconName();
            if (!path.isEmpty()) {
                if (!path.contains("/") && !path.contains("\\")) {
                    editIcon->setText("theme:" + path);
                } else {
                    editIcon->setText(path);
                }
            }
        }
    });

    QLineEdit* editCommand = nullptr;
    if (type == "custom") {
        QHBoxLayout* layCmd = new QHBoxLayout();
        layCmd->addWidget(new QLabel("Command:", &dlg));
        editCommand = new QLineEdit(command, &dlg);
        layCmd->addWidget(editCommand);
        lay->addLayout(layCmd);
    }

    QHBoxLayout* layButtons = new QHBoxLayout();
    QPushButton* btnSave = new QPushButton("Save", &dlg);
    QPushButton* btnCancel = new QPushButton("Cancel", &dlg);
    layButtons->addWidget(btnSave);
    layButtons->addWidget(btnCancel);
    lay->addLayout(layButtons);

    connect(btnSave, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(btnCancel, &QPushButton::clicked, &dlg, &QDialog::reject);

    if (dlg.exec() == QDialog::Accepted) {
        QString newName = editName->text().trimmed();
        QString newIcon = editIcon->text().trimmed();
        QString newCommand = editCommand ? editCommand->text().trimmed() : command;

        if (isDynamicDrive) {
            QSettings settings("Amifiles", "Amifiles");
            QString actualPath = command.startsWith("@internal:Go ") ? command.mid(13) : command;
            settings.remove("DrivesShortcuts/" + name);
            settings.setValue("DrivesShortcuts/" + newName, actualPath);
            if (!newIcon.isEmpty()) {
                settings.setValue("ShortcutsIcons/" + newName, newIcon);
            }
            updateDrivesList();
        } else {
            QSettings settings("Amifiles", "Amifiles");
            QString jsonStr = settings.value("custom_toolbars_v1").toString();
            QJsonArray arr;
            if (jsonStr.isEmpty()) {
                arr = ToolbarEditorDialog::getDefaultToolbarsJson();
            } else {
                arr = QJsonDocument::fromJson(jsonStr.toUtf8()).array();
            }

            for (int i = 0; i < arr.size(); ++i) {
                QJsonObject tbObj = arr[i].toObject();
                if (tbObj["id"].toString() == tbId) {
                    QJsonArray items = tbObj["items"].toArray();
                    if (tbId == "tb_drives" || tbId == "drivesToolBar") {
                        // Match custom item by properties since the toolbar has dynamic/system drives mixed in
                        int jsonIdx = -1;
                        for (int j = 0; j < items.size(); ++j) {
                            QJsonObject item = items[j].toObject();
                            if (item["type"].toString() == type &&
                                item["name"].toString() == name &&
                                item["icon"].toString() == icon &&
                                item["command"].toString() == command &&
                                item["id"].toString() == actId) {
                                jsonIdx = j;
                                break;
                            }
                        }
                        if (jsonIdx >= 0) {
                            QJsonObject item = items[jsonIdx].toObject();
                            item["name"] = newName;
                            item["icon"] = newIcon;
                            if (type == "custom") {
                                item["command"] = newCommand;
                            }
                            items[jsonIdx] = item;
                            tbObj["items"] = items;
                            arr[i] = tbObj;
                            break;
                        }
                    } else {
                        int idx = tb->actions().indexOf(act);
                        if (idx >= 0 && idx < items.size()) {
                            QJsonObject item = items[idx].toObject();
                            item["name"] = newName;
                            item["icon"] = newIcon;
                            if (type == "custom") {
                                item["command"] = newCommand;
                            }
                            items[idx] = item;
                            tbObj["items"] = items;
                            arr[i] = tbObj;
                            break;
                        }
                    }
                }
            }

            settings.setValue("custom_toolbars_v1", QJsonDocument(arr).toJson(QJsonDocument::Compact));
            if (tbId == "customToolBar") {
                syncCustomButtonsFromJson();
            }
            rebuildToolBars();
        }
    }
}

void MainWindow::removeToolbarItem(QToolBar* tb, QAction* act) {
    QString tbId = tb->objectName();
    QString name = act->property("name").toString();
    bool isDynamicDrive = act->property("is_dynamic_drive").toBool();

    if (isDynamicDrive) {
        QSettings settings("Amifiles", "Amifiles");
        settings.remove("DrivesShortcuts/" + name);
        updateDrivesList();
    } else {
        QSettings settings("Amifiles", "Amifiles");
        QString jsonStr = settings.value("custom_toolbars_v1").toString();
        QJsonArray arr;
        if (jsonStr.isEmpty()) {
            arr = ToolbarEditorDialog::getDefaultToolbarsJson();
        } else {
            arr = QJsonDocument::fromJson(jsonStr.toUtf8()).array();
        }

        for (int i = 0; i < arr.size(); ++i) {
            QJsonObject tbObj = arr[i].toObject();
            if (tbObj["id"].toString() == tbId) {
                QJsonArray items = tbObj["items"].toArray();
                if (tbId == "tb_drives" || tbId == "drivesToolBar") {
                    // Match custom item by properties since the toolbar has dynamic/system drives mixed in
                    int jsonIdx = -1;
                    for (int j = 0; j < items.size(); ++j) {
                        QJsonObject item = items[j].toObject();
                        if (item["type"].toString() == act->property("type").toString() &&
                            item["name"].toString() == act->property("name").toString() &&
                            item["icon"].toString() == act->property("icon").toString() &&
                            item["command"].toString() == act->property("command").toString() &&
                            item["id"].toString() == act->property("id").toString()) {
                            jsonIdx = j;
                            break;
                        }
                    }
                    if (jsonIdx >= 0) {
                        items.removeAt(jsonIdx);
                        tbObj["items"] = items;
                        arr[i] = tbObj;
                        break;
                    }
                } else {
                    int idx = tb->actions().indexOf(act);
                    if (idx >= 0 && idx < items.size()) {
                        items.removeAt(idx);
                        tbObj["items"] = items;
                        arr[i] = tbObj;
                        break;
                    }
                }
            }
        }

        settings.setValue("custom_toolbars_v1", QJsonDocument(arr).toJson(QJsonDocument::Compact));
        if (tbId == "customToolBar") {
            syncCustomButtonsFromJson();
        }
        rebuildToolBars();
    }
}

void MainWindow::handleToolbarDrop(const QString& sourceTbId, int sourceIdx, const QString& targetTbId, int targetIdx,
                                   const QString& type, const QString& actId, const QString& name, const QString& icon,
                                   const QString& command, bool isDynamicDrive) {
    QSettings settings("Amifiles", "Amifiles");
    QString jsonStr = settings.value("custom_toolbars_v1").toString();
    QJsonArray arr;
    if (jsonStr.isEmpty()) {
        arr = ToolbarEditorDialog::getDefaultToolbarsJson();
    } else {
        arr = QJsonDocument::fromJson(jsonStr.toUtf8()).array();
    }

    if (!isDynamicDrive && !sourceTbId.isEmpty() && sourceIdx >= 0) {
        for (int i = 0; i < arr.size(); ++i) {
            QJsonObject tbObj = arr[i].toObject();
            if (tbObj["id"].toString() == sourceTbId) {
                QJsonArray items = tbObj["items"].toArray();
                if (sourceIdx < items.size()) {
                    items.removeAt(sourceIdx);
                    if (sourceTbId == targetTbId && sourceIdx < targetIdx) {
                        targetIdx--;
                    }
                    tbObj["items"] = items;
                    arr[i] = tbObj;
                }
                break;
            }
        }
    }

    QJsonObject newItem;
    newItem["type"] = type;
    newItem["name"] = name;
    newItem["icon"] = icon;
    if (type == "internal") {
        newItem["id"] = actId;
    } else if (type == "custom") {
        newItem["command"] = command;
    }

    for (int i = 0; i < arr.size(); ++i) {
        QJsonObject tbObj = arr[i].toObject();
        if (tbObj["id"].toString() == targetTbId) {
            QJsonArray items = tbObj["items"].toArray();
            targetIdx = qBound(0, targetIdx, items.size());
            items.insert(targetIdx, newItem);
            tbObj["items"] = items;
            arr[i] = tbObj;
            break;
        }
    }

    settings.setValue("custom_toolbars_v1", QJsonDocument(arr).toJson(QJsonDocument::Compact));
    if (targetTbId == "customToolBar" || sourceTbId == "customToolBar") {
        syncCustomButtonsFromJson();
    }
    rebuildToolBars();
}

void MainWindow::onScreenGrabAction() {
    ScreenGrabDialog dlg(this);
    dlg.exec();
}

void MainWindow::onAdvancedTagEditorAction() {
    QStringList paths;
    if (m_activePanel) {
        paths = m_activePanel->selectedPaths();
        if (paths.isEmpty()) {
            paths.append(m_activePanel->currentPath());
        }
    }
    
    AdvancedTagEditorDialog dlg(paths, this);
    if (dlg.exec() == QDialog::Accepted) {
        if (m_activePanel) {
            m_activePanel->refresh();
        }
    }
}

void MainWindow::updateActiveRuleLayoutSetting(const QString& field, bool value) {
    if (m_isApplyingFolderProfile) return;
    QString targetRuleName = "default";
    if (m_hasActiveFolderRule) {
        targetRuleName = m_activeFolderRule.name;
    }
    for (auto& r : m_folderRules) {
        if (r.name.compare(targetRuleName, Qt::CaseInsensitive) == 0) {
            if (r.isLocked) return;
            if (field == "drivesToolbarVisible") {
                r.drivesToolbarVisible = value;
                r.overrideDrivesToolbar = true;
            } else if (field == "centerOpsVisible") {
                r.centerOpsVisible = value;
                r.overrideCenterOps = true;
            } else if (field == "consoleVisible") {
                r.consoleVisible = value;
                r.overrideConsole = true;
            } else if (field == "previewVisible") {
                r.previewVisible = value;
                r.overridePreview = true;
            } else if (field == "favoritesSidebarVisible") {
                r.favoritesSidebarVisible = value;
                r.overrideFavoritesSidebar = true;
            } else if (field == "dualPaneActive") {
                r.dualPaneActive = value;
                r.overrideDualPane = true;
            } else if (field == "horizontalSplitActive") {
                r.horizontalSplitActive = value;
                r.overrideHorizontalSplit = true;
            }

            if (m_hasActiveFolderRule && m_activeFolderRule.name == r.name) {
                if (field == "drivesToolbarVisible") {
                    m_activeFolderRule.drivesToolbarVisible = value;
                    m_activeFolderRule.overrideDrivesToolbar = true;
                } else if (field == "centerOpsVisible") {
                    m_activeFolderRule.centerOpsVisible = value;
                    m_activeFolderRule.overrideCenterOps = true;
                } else if (field == "consoleVisible") {
                    m_activeFolderRule.consoleVisible = value;
                    m_activeFolderRule.overrideConsole = true;
                } else if (field == "previewVisible") {
                    m_activeFolderRule.previewVisible = value;
                    m_activeFolderRule.overridePreview = true;
                } else if (field == "favoritesSidebarVisible") {
                    m_activeFolderRule.favoritesSidebarVisible = value;
                    m_activeFolderRule.overrideFavoritesSidebar = true;
                } else if (field == "dualPaneActive") {
                    m_activeFolderRule.dualPaneActive = value;
                    m_activeFolderRule.overrideDualPane = true;
                } else if (field == "horizontalSplitActive") {
                    m_activeFolderRule.horizontalSplitActive = value;
                    m_activeFolderRule.overrideHorizontalSplit = true;
                }
            }
            saveFolderRules();
            break;
        }
    }
}

void MainWindow::onAuditFolderIntegrity() {
    if (!m_activePanel) return;
    QString path = m_activePanel->currentPath();
    FolderIntegrityDialog dlg(path, true, this);
    dlg.exec();
}

void MainWindow::onGenerateFolderIntegrity() {
    if (!m_activePanel) return;
    QString path = m_activePanel->currentPath();
    FolderIntegrityDialog dlg(path, false, this);
    dlg.exec();
}

void MainWindow::onShowFileHistory() {
    if (!m_activePanel) return;
    QStringList selected = m_activePanel->selectedPaths();
    if (selected.isEmpty()) return;
    FileHistoryDialog dlg(selected.first(), this);
    dlg.exec();
}

void MainWindow::onFileAssociationsAction() {
    FileAssociationsDialog dlg(this);
    dlg.exec();
}
