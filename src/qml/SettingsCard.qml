import QtQuick
import org.kde.kirigamiaddons.formcard as FormCard
import org.galgal.linux

// A settings card. FormCard sets its own colour set, so the chosen modern look has to be applied to it directly.
FormCard.FormCard {
    id: card

    ThemeApplier {
        target: card
        card: true
    }
}
