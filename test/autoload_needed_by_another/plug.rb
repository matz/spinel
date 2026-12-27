module Plug
  autoload :Base, "#{__dir__}/plug/base"
  if ARGV.size > 5
    autoload :Extra, "#{__dir__}/plug/extra"
    p Extra.superclass
  end
end
