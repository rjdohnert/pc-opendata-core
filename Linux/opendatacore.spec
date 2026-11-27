Name:           opendatacore
Version:        27.04
Release:        1%{?dist}
Summary:        Compact, serverless embedded database engine for reliable local data storage
License:        BSD-3-Clause
URL:            https://github.com/PC-OpenSystems/pc-opendata-core
Source0:        %{name}-%{version}.tar.gz
Vendor:         PC/OpenSystems LLC

Provides:       pc-opendata-core = %{version}-%{release}

BuildRequires:  gcc
BuildRequires:  binutils

%description
PC/OpenData Core is a self-contained relational database engine designed to be
embedded in phones, tablets, applications, games, appliances, edge devices,
load balancers, and other constrained hosts. It provides transactional local
persistence without deploying or managing a database server.

%package devel
Summary:        Development headers and static library for PC/OpenData Core
Requires:       %{name}%{?_isa} = %{version}-%{release}
Provides:       pc-opendata-core-devel = %{version}-%{release}

%description devel
The %{name}-devel package contains the C header files and static library
for developing applications that embed PC/OpenData Core.

%prep
%autosetup

%build
# Build native binary and static library
./tools/build.sh release full

%check
# Run self-tests and ABI validation
./bin/opendatacore --self-test
./bin/abi-test

%install
rm -rf %{buildroot}
install -D -p -m 0755 bin/opendatacore %{buildroot}%{_bindir}/opendatacore
install -D -p -m 0644 bin/libopendata.a %{buildroot}%{_libdir}/libopendata.a

install -d -m 0755 %{buildroot}%{_includedir}
install -p -m 0644 include/opendatacore.h %{buildroot}%{_includedir}/opendatacore.h
install -p -m 0644 include/opendatacore_extension.h %{buildroot}%{_includedir}/opendatacore_extension.h
install -p -m 0644 include/opendatacore_version.h %{buildroot}%{_includedir}/opendatacore_version.h

%files
%license license.txt
%doc readme.md user_guide.md ARCHITECTURE.md DEVELOPER.md
%{_bindir}/opendatacore

%files devel
%{_includedir}/opendatacore*.h
%{_libdir}/libopendata.a

%changelog
* Fri Nov 27 2026 PC/OpenSystems LLC <packaging@pc-opensystems.com> - 27.04-1
- Initial RPM release for Azure Linux 4
