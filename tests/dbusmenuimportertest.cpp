/* This file is part of the dbusmenu-qt library
   Copyright 2010 Canonical
   Author: Aurelien Gateau <aurelien.gateau@canonical.com>

   This library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Library General Public
   License (LGPL) as published by the Free Software Foundation;
   either version 2 of the License, or (at your option) any later
   version.

   This library is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   Library General Public License for more details.

   You should have received a copy of the GNU Library General Public License
   along with this library; see the file COPYING.LIB.  If not, write to
   the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
   Boston, MA 02110-1301, USA.
*/
// Self
#include "dbusmenuimportertest.h"

// Qt
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QIcon>
#include <QLatin1StringView>
#include <QMenu>
#include <QtTest>

// DBusMenuLXQt
#include <dbusmenuexporter.h>
#include <dbusmenuimporter.h>
#include <debug_p.h>

// Local
#include "testutils.h"

using namespace Qt::Literals::StringLiterals;

QTEST_MAIN(DBusMenuImporterTest)

static constexpr QLatin1StringView TEST_SERVICE = "com.canonical.dbusmenu-lxqt-test"_L1;
static constexpr QLatin1StringView TEST_OBJECT_PATH = "/TestMenuBar"_L1;

Q_DECLARE_METATYPE(QAction*)

void DBusMenuImporterTest::initTestCase()
{
    qRegisterMetaType<QAction*>("QAction*");
    QVERIFY(QDBusConnection::sessionBus().registerService(TEST_SERVICE));
}

void DBusMenuImporterTest::cleanup()
{
    waitForDeferredDeletes();
}

void DBusMenuImporterTest::testStandardItem()
{
    QMenu inputMenu;
    inputMenu.addAction("Test"_L1);
    DBusMenuExporter exporter(TEST_OBJECT_PATH, &inputMenu);

    DBusMenuImporter importer(TEST_SERVICE, TEST_OBJECT_PATH);
    QTest::qWait(500);

    QMenu *outputMenu = importer.menu();
    QCOMPARE(outputMenu->actions().count(), 1);
    QAction *outputAction = outputMenu->actions().first();
    QCOMPARE(outputAction->text(), "Test"_L1);
}

void DBusMenuImporterTest::testAddingNewItem()
{
    QMenu inputMenu;
    inputMenu.addAction("Test"_L1);
    DBusMenuExporter exporter(TEST_OBJECT_PATH, &inputMenu);

    DBusMenuImporter importer(TEST_SERVICE, TEST_OBJECT_PATH);
    QTest::qWait(500);
    QMenu *outputMenu = importer.menu();
    QCOMPARE(outputMenu->actions().count(), inputMenu.actions().count());

    inputMenu.addAction("Test2"_L1);
    inputMenu.addAction("Test3"_L1);
    QTest::qWait(2000); // see "LAYOUT_UPDATE_TIMEOUT" in the c-tor of "DBusMenuImporter"
    QCOMPARE(outputMenu->actions().count(), inputMenu.actions().count());
}

void DBusMenuImporterTest::testShortcut()
{
    QMenu inputMenu;
    QAction *action = inputMenu.addAction("Test"_L1);
    action->setShortcut(Qt::CTRL | Qt::Key_S);
    DBusMenuExporter exporter(TEST_OBJECT_PATH, &inputMenu);

    DBusMenuImporter importer(TEST_SERVICE, TEST_OBJECT_PATH);
    QTest::qWait(500);
    QMenu *outputMenu = importer.menu();

    QAction *outputAction = outputMenu->actions().at(0);
    QCOMPARE(outputAction->shortcut(), action->shortcut());
}

void DBusMenuImporterTest::testDeletingImporterWhileWaitingForAboutToShow()
{
    // Start test program and wait for it to be ready
    QProcess slowMenuProcess;
    slowMenuProcess.start("./slowmenu"_L1);
    QTest::qWait(500);

    // Create importer and wait for the menu
    DBusMenuImporter *importer = new DBusMenuImporter(TEST_SERVICE, TEST_OBJECT_PATH);
    QTest::qWait(500);

    QMenu *outputMenu = importer->menu();
    QTimer::singleShot(100, importer, SLOT(deleteLater()));
    outputMenu->popup(QPoint(0, 0));

    // If it crashes, it will crash while waiting there
    QTest::qWait(500);

    // Done, stop our test program
    slowMenuProcess.close();
    slowMenuProcess.waitForFinished();
}

void DBusMenuImporterTest::testDynamicMenu()
{
    QMenu rootMenu;
    QAction* a1 = new QAction("a1"_L1, &rootMenu);
    QAction* a2 = new QAction("a2"_L1, &rootMenu);
    MenuFiller rootMenuFiller(&rootMenu);
    rootMenuFiller.addAction(a1);
    rootMenuFiller.addAction(a2);

    QMenu subMenu;
    MenuFiller subMenuFiller(&subMenu);
    subMenuFiller.addAction(new QAction("a3"_L1, &subMenu));

    a1->setMenu(&subMenu);

    DBusMenuExporter exporter(TEST_OBJECT_PATH, &rootMenu);

    // Import this menu
    DBusMenuImporter importer(TEST_SERVICE, TEST_OBJECT_PATH);
    QTest::qWait(500);
    QMenu *outputMenu = importer.menu();

    // There should be no children for now
    QCOMPARE(outputMenu->actions().count(), 0);

    // Update menu, a1 and a2 should get added
    QSignalSpy spy(&importer, SIGNAL(menuUpdated()));
    QSignalSpy spyOld(&importer, SIGNAL(menuReadyToBeShown()));
    importer.updateMenu();
    while (spy.isEmpty()) {
        QTest::qWait(500);
    }

    QCOMPARE(outputMenu->actions().count(), 2);
    QTest::qWait(500);
    QAction* a1Output = outputMenu->actions().first();

    // a1Output should have an empty menu
    QMenu* a1OutputMenu = a1Output->menu();
    QVERIFY(a1OutputMenu);
    QCOMPARE(a1OutputMenu->actions().count(), 0);

    // Show a1OutputMenu, a3 should get added
    QMetaObject::invokeMethod(a1OutputMenu, "aboutToShow");
    QTest::qWait(500);

    QCOMPARE(a1OutputMenu->actions().count(), 1);

    // menuUpdated() and menuReadyToBeShown() should only have been emitted
    // once
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spyOld.count(), 1);
}

void DBusMenuImporterTest::testActionActivationRequested()
{
    // Export a menu
    QMenu inputMenu;
    QAction *inputA1 = inputMenu.addAction("a1"_L1);
    QAction *inputA2 = inputMenu.addAction("a2"_L1);
    DBusMenuExporter exporter(TEST_OBJECT_PATH, &inputMenu);

    // Import the menu
    DBusMenuImporter importer(TEST_SERVICE, TEST_OBJECT_PATH);
    QSignalSpy spy(&importer, SIGNAL(actionActivationRequested(QAction*)));

    QTest::qWait(500);
    QMenu *outputMenu = importer.menu();

    // Get matching output actions
    QCOMPARE(outputMenu->actions().count(), 2);
    QAction *outputA1 = outputMenu->actions().at(0);
    QAction *outputA2 = outputMenu->actions().at(1);

    // Request activation
    exporter.activateAction(inputA1);
    exporter.activateAction(inputA2);

    // Check we received the signal in the right order
    QTest::qWait(500);
    QCOMPARE(spy.count(), 2);
    QCOMPARE(spy.takeFirst().at(0).value<QAction*>(), outputA1);
    QCOMPARE(spy.takeFirst().at(0).value<QAction*>(), outputA2);
}

void DBusMenuImporterTest::testActionsAreDeletedWhenImporterIs()
{
    // Export a menu
    QMenu inputMenu;
    inputMenu.addAction("a1"_L1);
    QMenu *inputSubMenu = inputMenu.addMenu("subMenu"_L1);
    inputSubMenu->addAction("a2"_L1);
    DBusMenuExporter exporter(TEST_OBJECT_PATH, &inputMenu);

    // Import the menu
    DBusMenuImporter *importer = new DBusMenuImporter(TEST_SERVICE, TEST_OBJECT_PATH);
    QTest::qWait(500);

    // Put all items of the menu in a list of QPointers
    QList< QPointer<QObject> > children;

    QMenu *outputMenu = importer->menu();
    QCOMPARE(outputMenu->actions().count(), 2);
    QMenu *outputSubMenu = outputMenu->actions().at(1)->menu();
    QVERIFY(outputSubMenu);
    // Fake aboutToShow so that outputSubMenu is populated
    QMetaObject::invokeMethod(outputSubMenu, "aboutToShow");
    QCOMPARE(outputSubMenu->actions().count(), 1);

    children << outputMenu->actions().at(0);
    children << outputMenu->actions().at(1);
    children << outputSubMenu;
    children << outputSubMenu->actions().at(0);

    delete importer;
    waitForDeferredDeletes();

    // There should be only invalid pointers in children
    for (QPointer<QObject> child : std::as_const(children)) {
        //qDebug() << child;
        QVERIFY(child.isNull());
    }
}

void DBusMenuImporterTest::testIconData()
{
    // Create an icon
    QImage img(16, 16, QImage::Format_ARGB32);
    {
        QPainter painter(&img);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        QRect rect = img.rect();
        painter.fillRect(rect, Qt::transparent);
        rect.adjust(2, 2, -2, -2);
        painter.fillRect(rect, Qt::red);
        rect.adjust(2, 2, -2, -2);
        painter.fillRect(rect, Qt::green);
    }
    QIcon inputIcon(QPixmap::fromImage(img));

    // Export a menu
    QMenu inputMenu;
    QAction *a1 = inputMenu.addAction("a1"_L1);
    a1->setIcon(inputIcon);
    DBusMenuExporter exporter(TEST_OBJECT_PATH, &inputMenu);

    // Import the menu
    DBusMenuImporter *importer = new DBusMenuImporter(TEST_SERVICE, TEST_OBJECT_PATH);
    QTest::qWait(500);

    // Check icon of action
    QMenu *outputMenu = importer->menu();
    QCOMPARE(outputMenu->actions().count(), 1);

    QIcon outputIcon = outputMenu->actions().first()->icon();
    QVERIFY(!outputIcon.isNull());

    QImage result = outputIcon.pixmap(16).toImage();
    QString origBytes, resultBytes;
    img.save(origBytes);
    result.save(resultBytes);
    QCOMPARE(origBytes,resultBytes);
}

void DBusMenuImporterTest::testInvisibleItem()
{
    QMenu inputMenu;
    QAction *action = inputMenu.addAction("Test"_L1);
    DBusMenuExporter exporter(TEST_OBJECT_PATH, &inputMenu);

    DBusMenuImporter importer(TEST_SERVICE, TEST_OBJECT_PATH);
    QTest::qWait(500);

    QMenu *outputMenu = importer.menu();
    QCOMPARE(outputMenu->actions().count(), 1);
    QAction *outputAction = outputMenu->actions().first();

    QVERIFY(outputAction->isVisible());

    // Hide the action
    action->setVisible(false);
    QTest::qWait(500);
    QVERIFY(!outputAction->isVisible());

    // Show the action
    action->setVisible(true);
    QTest::qWait(500);
    QVERIFY(outputAction->isVisible());
}

void DBusMenuImporterTest::testDisabledItem()
{
    QMenu inputMenu;
    QAction *action = inputMenu.addAction("Test"_L1);
    DBusMenuExporter exporter(TEST_OBJECT_PATH, &inputMenu);

    DBusMenuImporter importer(TEST_SERVICE, TEST_OBJECT_PATH);
    QTest::qWait(500);

    QMenu *outputMenu = importer.menu();
    QCOMPARE(outputMenu->actions().count(), 1);
    QAction *outputAction = outputMenu->actions().first();
    QVERIFY(outputAction->isEnabled());

    // Disable the action
    DMDEBUG << "Disabling";
    action->setEnabled(false);
    QTest::qWait(500);
    QVERIFY(!outputAction->isEnabled());

    // Enable the action
    action->setEnabled(true);
    QTest::qWait(500);
    QVERIFY(outputAction->isEnabled());
}

// Counts the resize events of a watched widget.
class ResizeWatcher : public QObject
{
public:
    int count = 0;

protected:
    bool eventFilter(QObject * /*obj*/, QEvent *event) override
    {
        if (event->type() == QEvent::Resize) {
            ++count;
        }
        return false;
    }
};

void DBusMenuImporterTest::testVisibleMenuKeepsSizeOnLayoutUpdate()
{
    QMenu inputMenu;
    inputMenu.addAction("a1"_L1);
    inputMenu.addAction("a2"_L1);
    DBusMenuExporter exporter(TEST_OBJECT_PATH, &inputMenu);

    DBusMenuImporter importer(TEST_SERVICE, TEST_OBJECT_PATH);
    QTest::qWait(500);

    QMenu *outputMenu = importer.menu();
    QCOMPARE(outputMenu->actions().count(), 2);
    // Like some LXQt themes: an empty menu is 0x0 with any style.
    outputMenu->setStyleSheet("QMenu { margin: 0px; padding: 0px; border: none; }"_L1);
    outputMenu->popup(QPoint(0, 0));
    QTRY_VERIFY(outputMenu->isVisible());
    ResizeWatcher watcher;
    outputMenu->installEventFilter(&watcher);

    // Rebuild the whole menu with new ids, like nm-applet after each Wi-Fi scan.
    inputMenu.clear();
    inputMenu.addAction("b1"_L1);
    inputMenu.addAction("b2"_L1);
    QTest::qWait(2500); // see "LAYOUT_UPDATE_TIMEOUT" in the c-tor of "DBusMenuImporter"

    QCOMPARE(outputMenu->actions().first()->text(), "b1"_L1);
    QVERIFY(outputMenu->isVisible());
    QCOMPARE(watcher.count, 0); // the same number of items: no resize at all

    // A new item: only one resize, to the new size.
    inputMenu.addAction("b3"_L1);
    QTest::qWait(2500);

    QCOMPARE(outputMenu->actions().count(), 3);
    QVERIFY(outputMenu->isVisible());
    QCOMPARE(watcher.count, 1);
    QCOMPARE(outputMenu->size(), outputMenu->sizeHint());
    outputMenu->removeEventFilter(&watcher);
    outputMenu->hide();
}

void DBusMenuImporterTest::testSubmenuUnderMouseOnLayoutUpdate()
{
    QMenu inputMenu;
    QMenu inputSubMenu;
    inputSubMenu.addAction("s1"_L1);
    inputMenu.addAction("a1"_L1);
    inputMenu.addAction("Networks"_L1)->setMenu(&inputSubMenu);
    DBusMenuExporter exporter(TEST_OBJECT_PATH, &inputMenu);

    DBusMenuImporter importer(TEST_SERVICE, TEST_OBJECT_PATH);
    QTest::qWait(500);

    QMenu *outputMenu = importer.menu();
    outputMenu->popup(QPoint(50, 50));
    QTRY_VERIFY(outputMenu->isVisible());

    // Open the submenu with the mouse, which starts the timers of QMenu.
    const QPoint pos = outputMenu->actionGeometry(outputMenu->actions().at(1)).center();
    QTest::mouseMove(outputMenu, pos - QPoint(3, 0));
    QTest::mouseMove(outputMenu, pos);
    QTRY_VERIFY(outputMenu->actions().at(1)->menu()->isVisible());

    // Rebuild the whole menu with new ids, like nm-applet after each Wi-Fi scan.
    QMenu newInputSubMenu;
    newInputSubMenu.addAction("s1"_L1);
    QPointer<QAction> oldAction = outputMenu->actions().at(1);
    inputMenu.clear();
    inputMenu.addAction("a1"_L1);
    inputMenu.addAction("Networks"_L1)->setMenu(&newInputSubMenu);

    // Move the mouse over the item until it is replaced, then let the timers of
    // QMenu run: they should not use the old item or close the submenu.
    for (int i = 0; i < 400 && oldAction; ++i) {
        QTest::mouseMove(outputMenu, pos + QPoint(i % 2, 0));
        QTest::qWait(10);
    }
    QVERIFY(!oldAction);
    QTest::qWait(1500);

    QVERIFY(outputMenu->isVisible());
    QVERIFY(outputMenu->actions().at(1)->menu()->isVisible());

    // The old submenu is not left behind.
    waitForDeferredDeletes();
    QCOMPARE(outputMenu->findChildren<QMenu*>(Qt::FindDirectChildrenOnly).count(), 1);
    outputMenu->hide();
}

void DBusMenuImporterTest::testVisibleMenuSizeAfterLayoutUpdate_data()
{
    QTest::addColumn<QStringList>("before");
    QTest::addColumn<QStringList>("after");

    QTest::newRow("shorter labels") << QStringList{"a label that is much longer than the new one"_L1, "a2"_L1}
                                    << QStringList{"b1"_L1, "b2"_L1};

    // More items than the screen can show: some styles use several columns.
    QStringList before;
    QStringList after;
    for (int i = 0; i < 80; ++i) {
        before << u"a%1"_s.arg(i);
        after << u"b%1"_s.arg(i);
    }
    QTest::newRow("many items") << before << after;
}

void DBusMenuImporterTest::testVisibleMenuSizeAfterLayoutUpdate()
{
    QFETCH(QStringList, before);
    QFETCH(QStringList, after);

    QMenu inputMenu;
    for (const QString &text : std::as_const(before)) {
        inputMenu.addAction(text);
    }
    DBusMenuExporter exporter(TEST_OBJECT_PATH, &inputMenu);

    DBusMenuImporter importer(TEST_SERVICE, TEST_OBJECT_PATH);
    QTest::qWait(500);

    QMenu *outputMenu = importer.menu();
    outputMenu->popup(QPoint(0, 0));
    QTRY_VERIFY(outputMenu->isVisible());

    inputMenu.clear();
    for (const QString &text : std::as_const(after)) {
        inputMenu.addAction(text);
    }
    QTest::qWait(2500); // see "LAYOUT_UPDATE_TIMEOUT" in the c-tor of "DBusMenuImporter"

    QCOMPARE(outputMenu->actions().first()->text(), after.first());
    QVERIFY(outputMenu->isVisible());

    // The size should be that of a new menu with the same items. The size hint
    // of "outputMenu" is not enough because it may be based on cached values.
    QMenu newMenu;
    for (const QString &text : std::as_const(after)) {
        newMenu.addAction(text);
    }
    QCOMPARE(outputMenu->size(), newMenu.sizeHint());
    outputMenu->hide();
}
