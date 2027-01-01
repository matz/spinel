# A program with places that spinel refuses: an include and a prepend, in
# a method body, of the modules that the caller gives. With `xpin compile
# --select`, the interpreter runs each such call, with the self and the
# locals of its place. The interpreter alone has the modules among the
# ancestors, so the code that calls their methods is in plugins/mixin.rb.
class Base
  def self.helpers(*extensions)
    include(*extensions) if extensions.any?
  end

  def self.first(*extensions)
    prepend(*extensions)
  end

  def title = "base"
end

# a module of the compiled part
module Format
  def bold(text) = "<b>#{text}</b>"
end

class Page < Base
end

Page.helpers(Format)
load File.join(__dir__, "../plugins", ARGV.fetch(0, "mixin.rb"))
