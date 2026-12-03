import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: window

    property int currentView: 0

    visible: true
    width: 1360
    height: 860
    minimumWidth: 1080
    minimumHeight: 700
    title: "Цифровой наставник — дашборд"
    color: Theme.bg

    Binding {
        target: Theme
        property: "dark"
        value: controller.theme !== "light"
    }

    Shortcut {
        sequence: "F5"
        onActivated: controller.syncNow(false)
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            Layout.preferredWidth: 236
            Layout.fillHeight: true
            currentView: window.currentView
            onViewSelected: function(index) { window.currentView = index }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            StackLayout {
                anchors.fill: parent
                currentIndex: window.currentView

                DashboardPage {
                    onNavigateSettings: window.currentView = 2
                }

                ParticipantsPage {
                }

                SettingsPage {
                }
            }
        }
    }

    Toast {
        id: toast
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 24
        z: 100
    }

    Connections {
        target: controller

        function onToast(message, error) {
            toast.show(message, error);
        }
    }
}
