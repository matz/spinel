# A nested class of the name of a package's native class (strscan's
# StringScanner), in a file an autoload loads, beside a require of a path
# the run computes that is never called: the nested class has a name of its
# own and subclasses the native one.
$LOAD_PATH.unshift File.join(__dir__, "autoload_nested_strscan_subclass")
module App
  module Parser
    autoload :App, "lib/parser"
  end

  module Utils
    autoload :StringScanner, "lib/scanner"
  end
end

def load_plugin(name)
  require "lib/#{name}"
end

s = App::Utils::StringScanner.new("abc")
puts s.rest
p s.two, s.class, s.is_a?(::StringScanner)
