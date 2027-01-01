# frozen_string_literal: true

# load the C extension
#
# spinel: the declarations of the C extension, one file. The gem probes for a
# precompiled extension under the running Ruby version first, by a computed
# path under a rescue, which would load this file at no fixed point of the
# load order; the extension is compiled into the program here.
require "nokogiri/nokogiri"
