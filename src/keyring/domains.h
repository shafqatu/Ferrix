#pragma once
// Which saved logins belong to a website. A login saved for "github.com"
// fills on "github.com", "www.github.com" and "gist.github.com", but never on
// "github.com.evil.example": logins match only within one registrable domain
// (the part of a host a person can register: "example.co.uk", not "co.uk").
// The public suffix list comes from Debian's publicsuffix package
// (/usr/share/publicsuffix/public_suffix_list.dat); without it a short
// built-in list of common multi-part suffixes is used.
#include <QString>
#include <QStringList>

namespace keyring::domains
{
/**
 * The host of a site the way logins store it: from a URL or a bare host,
 * lower-cased, IDN in ASCII, without "www.", a trailing dot, user info or
 * port. "" when it isn't a usable host.
 */
QString normalizeHost(const QString &urlOrHost);
/** "gist.github.com" → "github.com"; IP addresses and single labels are their own. */
QString registrableDomain(const QString &host);

enum class Match { None, Related, Subdomain, Exact };
/** How a page's host matches a saved login's host. */
Match match(const QString &savedHost, const QString &pageHost);

/** For tests: read the suffix list from another file ("" = the default). */
void setSuffixListPath(const QString &path);
}
