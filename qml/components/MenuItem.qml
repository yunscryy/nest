import QtQuick

QtObject {
    property string text: ""
    property string icon: ""
    property string trailingIcon: ""
    property string activeIcon: icon
    property string activeText: text
    property bool checkable: false
    property bool checked: false
    property bool disabled: false
    property bool separator: false
    property var value

    signal clicked
}
