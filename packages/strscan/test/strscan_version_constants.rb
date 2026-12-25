# The constants of the library itself: they raised NameError.
require "strscan"

p StringScanner::Version, StringScanner::Id, StringScanner::Version.frozen?, StringScanner.must_C_version
