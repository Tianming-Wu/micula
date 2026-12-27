#pragma once

namespace micula {

// Roles describe the control independently of its native representation.
enum class AccessibleRole {
    Button, Calendar, CheckBox, ComboBox, Edit,
    Hyperlink, Image, ListItem, List, Menu,
    MenuBar, MenuItem, ProgressBar, RadioButton, ScrollBar,
    Slider, Spinner, StatusBar, Tab, TabItem,
    Text, ToolBar, ToolTip, Tree, TreeItem,
    Custom, Group, Thumb, DataGrid, DataItem,
    Document, SplitButton, Window, Pane, Header,
    HeaderItem, Table, TitleBar, Separator, Switch,
    ScrollView
};

enum class AccessibleDirection {
    Parent = 0, NextSibling = 1, PreviousSibling = 2, FirstChild = 3, LastChild = 4
};

namespace detail {
// Preserve the integer contract of AccessibleType and Item::type for existing providers.
inline constexpr AccessibleRole legacyRoles[] = {
    AccessibleRole::Button, AccessibleRole::Calendar, AccessibleRole::CheckBox,
    AccessibleRole::ComboBox, AccessibleRole::Edit, AccessibleRole::Hyperlink,
    AccessibleRole::Image, AccessibleRole::ListItem, AccessibleRole::List,
    AccessibleRole::Menu, AccessibleRole::MenuBar, AccessibleRole::MenuItem,
    AccessibleRole::ProgressBar, AccessibleRole::RadioButton, AccessibleRole::ScrollBar,
    AccessibleRole::Slider, AccessibleRole::Spinner, AccessibleRole::StatusBar,
    AccessibleRole::Tab, AccessibleRole::TabItem, AccessibleRole::Text,
    AccessibleRole::ToolBar, AccessibleRole::ToolTip, AccessibleRole::Tree,
    AccessibleRole::TreeItem, AccessibleRole::Custom, AccessibleRole::Group,
    AccessibleRole::Thumb, AccessibleRole::DataGrid, AccessibleRole::DataItem,
    AccessibleRole::Document, AccessibleRole::SplitButton, AccessibleRole::Window,
    AccessibleRole::Pane, AccessibleRole::Header, AccessibleRole::HeaderItem,
    AccessibleRole::Table, AccessibleRole::TitleBar, AccessibleRole::Separator
};
constexpr int LegacyControlType(AccessibleRole role) {
    if (role == AccessibleRole::Switch) role = AccessibleRole::Button;
    if (role == AccessibleRole::ScrollView) role = AccessibleRole::Pane;
    int type = 50000;
    for (auto entry : legacyRoles) {
        if (entry == role) return type;
        ++type;
    }
    return 50025; // Custom
}

constexpr AccessibleRole RoleFromControlType(int type) {
    return type >= 50000 && type < 50000 + int(sizeof(legacyRoles) / sizeof(*legacyRoles))
        ? legacyRoles[type - 50000] : AccessibleRole::Custom;
}
} // namespace detail
} // namespace micula
