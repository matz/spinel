# An autoload whose file cannot be loaded, for a gem or a file that is not
# there, does not stop the program: each use of its constant raises the
# LoadError, whether or not the file had defined it by then, and defined?
# is no use.
$LOAD_PATH.unshift File.join(__dir__, "autoload_load_error")
module AleLib
  autoload :Partial, 'partial_feature'
  autoload :Gone, 'gone_feature'
  autoload :Nofile, 'ale_no_such_file_at_all'
  autoload :VALUE, 'value_feature'
  autoload :Fine, 'fine_feature'
end
autoload :AleTopGone, 'top_gone'
def t(n)
  2.times do
    begin
      r = yield
      puts "#{n}: #{r}"
    rescue LoadError => e
      puts "#{n}: #{e.class}"
    rescue NameError => e
      puts "#{n}: name error #{e.message}"
    end
  end
end
def use_partial = AleLib::Partial.hello
t("m") { use_partial }
t("p") { AleLib::Partial.name }
t("px") { AleLib::Partial::X }
t("in") { AleLib::Partial::Inner.new.hi }
t("cg") { AleLib.const_get(:Partial) }
t("cgs") { Object.const_get("AleLib::Partial") }
nm = ARGV.empty? ? :Partial : :Fine
t("cgd") { AleLib.const_get(nm) }
t("def") { defined?(AleLib::Partial) }
t("cd") { AleLib.const_defined?(:Partial) }
t("g") { AleLib::Gone }
t("gdef") { defined?(AleLib::Gone) }
t("nf") { AleLib::Nofile }
t("nfd") { defined?(AleLib::Nofile) }
t("v") { AleLib::VALUE }
t("v2") { AleLib::VALUE + 1 }
t("fine") { AleLib::Fine.hello }
t("top") { AleTopGone.new }
t("sup") { Class.new(AleTopGone) }
t("and") { nil && AleLib::Partial }
module AleLib
  def self.lex = Partial.hello
  def self.lexv = VALUE
end
t("lex") { AleLib.lex }
t("lexv") { AleLib.lexv }
begin
  class Sub < AleLib::Partial::K
  end
  puts "sub made"
rescue LoadError => e
  puts "sub #{e.class}"
end
begin
  class Inc
    include AleLib::Partial
  end
rescue LoadError => e
  puts "inc #{e.class}"
end
begin
  module AleLib
    module Partial
      Y = 1
    end
  end
  puts "reopened"
rescue LoadError => e
  puts "reopen #{e.class}"
end
