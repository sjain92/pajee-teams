#include "passkey.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QMetaEnum>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWebEngineWebAuthUxRequest>

void showPasskeyRequest(QWidget *parent, QWebEngineWebAuthUxRequest *request)
{
    using Request = QWebEngineWebAuthUxRequest;
    using State = Request::WebAuthUxState;
    auto *dialog = new QDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setWindowTitle("Security key — Pajee Teams");
    auto *layout = new QVBoxLayout(dialog);
    auto *origin = new QLabel(request->relyingPartyId(), dialog);
    origin->setTextFormat(Qt::PlainText);
    layout->addWidget(origin);
    auto *message = new QLabel(dialog);
    message->setWordWrap(true);
    layout->addWidget(message);
    auto *accounts = new QComboBox(dialog);
    layout->addWidget(accounts);
    auto *pin = new QLineEdit(dialog);
    pin->setEchoMode(QLineEdit::Password);
    pin->setPlaceholderText("Security key PIN");
    layout->addWidget(pin);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dialog);
    auto *ok = buttons->button(QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Cancel)->setText("Cancel passkey");
    layout->addWidget(buttons);
    QObject::connect(request, &QObject::destroyed, dialog, &QObject::deleteLater);
    QObject::connect(dialog, &QDialog::rejected, request, &Request::cancel);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QObject::connect(ok, &QPushButton::clicked, request, [=]{
        switch (request->state()) {
        case State::CollectPin:
            if (pin->text().isEmpty()) return;
            {
                const QString value = pin->text();
                pin->clear();
                request->setPin(value);
            }
            break;
        case State::SelectAccount: request->setSelectedAccount(accounts->currentText()); break;
        case State::RequestFailed: request->retry(); break;
        default: break;
        }
    });
    auto update = [=](State state) {
        if (state == State::Completed || state == State::Cancelled) {
            dialog->accept();
            return;
        }
        accounts->setVisible(state == State::SelectAccount);
        pin->setVisible(state == State::CollectPin);
        ok->setVisible(state == State::CollectPin || state == State::SelectAccount || state == State::RequestFailed);
        ok->setText(state == State::RequestFailed ? "Retry" : "Continue");
        switch (state) {
        case State::SelectAccount:
            accounts->clear();
            accounts->addItems(request->userNames());
            message->setText("Choose the account on your security key.");
            break;
        case State::CollectPin: {
            const auto info = request->pinRequest();
            QString text = info.reason == Request::PinEntryReason::Challenge
                ? "Enter your security key PIN." : "Choose a new PIN for your security key.";
            if (info.error != Request::PinEntryError::NoError)
                text += " The authenticator rejected the previous PIN.";
            if (info.remainingAttempts >= 0)
                text += QString(" Remaining attempts: %1.").arg(info.remainingAttempts);
            message->setText(text);
            pin->clear();
            pin->setFocus();
            break;
        }
        case State::RequestFailed:
            message->setText(QString("The security key request failed (%1). Retry, or cancel to return to Microsoft sign-in.")
                .arg(QMetaEnum::fromType<Request::RequestFailureReason>().valueToKey(int(request->requestFailureReason()))));
            break;
        default:
            message->setText("Connect or touch your security key. To use another sign-in method, cancel this request and choose an option offered by Microsoft.");
            break;
        }
        dialog->show();
    };
    QObject::connect(request, &Request::stateChanged, dialog, update);
    update(request->state());
}
