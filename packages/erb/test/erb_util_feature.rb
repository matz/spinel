# `require "erb/util"` gives ERB::Util, and `require "erb/version"` gives
# ERB::VERSION, with no `require "erb"` before them.
require "erb/util"
require "erb/version"

puts ERB::Util.html_escape("<a>&</a>")
puts ERB::Util.url_encode("a b")
p ERB::VERSION.class
