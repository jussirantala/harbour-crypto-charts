Name:       harbour-crypto-charts
Summary:    Crypto price charts from Kraken
Version:    0.2.0
Release:    1
License:    PolyForm-Noncommercial-1.0.0
URL:        https://github.com/jussirantala/harbour-crypto-charts
Source0:    %{name}-%{version}.tar.bz2
Requires:   sailfishsilica-qt5 >= 0.10.9
Requires:   qt5-qtwebsockets
BuildRequires:  pkgconfig(sailfishapp) >= 1.0.2
BuildRequires:  pkgconfig(Qt5Core)
BuildRequires:  pkgconfig(Qt5Qml)
BuildRequires:  pkgconfig(Qt5Quick)
BuildRequires:  pkgconfig(Qt5Network)
BuildRequires:  pkgconfig(Qt5WebSockets)
BuildRequires:  qt5-qttools-linguist
BuildRequires:  desktop-file-utils

%description
Price and candlestick charts for any Kraken trading pair from Kraken's public market data API
(no API key). Live over a WebSocket while the app is open; the cover shows
the same candles as the app, polled every five minutes. Not affiliated with
Kraken.

%prep
%setup -q -n %{name}-%{version}

%build
%qmake5
make %{?_smp_mflags}

%install
rm -rf %{buildroot}
%qmake5_install
desktop-file-install --delete-original --dir %{buildroot}%{_datadir}/applications \
    %{buildroot}%{_datadir}/applications/*.desktop

%files
%defattr(-,root,root,-)
%{_bindir}/%{name}
%{_datadir}/%{name}
%{_datadir}/applications/%{name}.desktop
%{_datadir}/icons/hicolor/*/apps/%{name}.png
