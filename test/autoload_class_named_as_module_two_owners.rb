# Two modules register an autoload of one name (kramdown's Parser::Kramdown
# and Converter::Kramdown, in module Kramdown): the top-level header
# `module KD` in a file one of them needs opens Object's KD, which neither
# autoload is of, so that file loads ahead of the class that needs it, as
# CRuby loads them
module KD
  module Parser
    autoload :Base, File.expand_path("autoload_class_named_as_module_two_owners/base", __dir__)
    autoload :KD, File.expand_path("autoload_class_named_as_module_two_owners/parser_kd", __dir__)
  end
  module Conv
    autoload :KD, File.expand_path("autoload_class_named_as_module_two_owners/conv_kd", __dir__)
  end
end
p KD::Parser.const_get(%w[KD Base][ARGV.size]).superclass
p KD::Conv::KD.superclass
