require "tmpdir"

# A require runs the file of an autoload constant: the constant is not
# defined while the file runs, and a module statement makes a new module.
Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  $LOAD_PATH.unshift(dir)
  def t; p yield; rescue Exception => e; puts "#{e.class}: #{e.message}"; end
  File.write("#{dir}/ar_mod.rb", <<~RUBY)
    module Outer
      p defined?(Mod), autoload?(:Mod), const_defined?(:Mod)
      begin; Mod; rescue NameError => e; puts e.message; end
      module Mod; def self.x = 1; end
      module Same; def self.x = 2; end
      class Klass; def self.x = 3; end
    end
  RUBY
  File.write("#{dir}/ar_abs.rb", "module Outer; module Abs; def self.x = 4; end; end\n")
  File.write("#{dir}/ar_two.rb", "module Outer; module One; end; module Two; def self.x = 5; end; end\n")
  File.write("#{dir}/ar_top.rb", "module ArTop; def self.x = 6; end\n")
  File.write("#{dir}/ar_none.rb", "p defined?(Outer::None)\n")
  File.write("#{dir}/ar_nest.rb", "require 'ar_nest2'\nmodule Outer; module Nest; def self.x = K; end; end\n")
  File.write("#{dir}/ar_nest2.rb", "module Outer; module Nest; K = 7; end; end\n")
  File.write("#{dir}/ar_raise.rb", "module Outer; module Bad; end; end\nraise 'bad' unless $ar_good\n")
  module Outer
    autoload :Mod, "ar_mod"
    autoload :Same, "ar_mod"
    autoload :Klass, "ar_mod.rb"
    autoload :One, "ar_two"
    autoload :Two, "ar_two"
    autoload :None, "ar_none"
    autoload :Nest, "ar_nest"
    autoload :Bad, "ar_raise"
  end
  Outer.autoload :Abs, "#{dir}/ar_abs"
  autoload :ArTop, "ar_top"
  t { require "ar_mod" }
  t { [Outer::Mod.x, Outer::Same.x, Outer::Klass.x] }
  t { require "#{dir}/ar_abs" }
  t { Outer::Abs.x }
  t { Outer::One }
  t { Outer::Two.x }
  t { require "ar_top" }
  t { ArTop.x }
  t { require "ar_none" }
  t { Outer::None }
  module Outer; p defined?(None), defined?(Outer::None); end
  t { require "ar_nest" }
  t { Outer::Nest.x }
  t { require "ar_raise" }
  t { Outer::Bad }
  $ar_good = true
  t { require "ar_raise" }
end
