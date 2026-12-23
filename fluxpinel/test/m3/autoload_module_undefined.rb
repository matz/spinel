require "tmpdir"

# `module X` on a name that an autoload registered loads the file; the module is reopened when the file defines
# it, and no new module is made when it does not (a class is, as CRuby does)
Dir.mktmpdir do |dir|
  File.write("#{dir}/nodef.rb", "puts 'nodef loaded'\n")
  File.write("#{dir}/defs.rb", "module Outer; module Defd; K = 1; end; end\n")
  $LOAD_PATH.unshift(dir)
  def t; p yield; rescue Exception => e; puts "#{e.class}: #{e.message}"; end
  module Outer
    autoload :A, "nodef"
    autoload :B, "nodef"
    autoload :C, "nodef"
    autoload :Defd, "defs"
  end
  t { module Outer; module A; end; end }
  t { Outer.constants.sort }
  t { module Outer; module B; end; end }
  t { module Outer; class C; end; end; Outer::C }
  t { module Outer; module Defd; L = 2; end; end; Outer::Defd.constants.sort }
  autoload :Top, "nodef"
  t { module Top; end }
  autoload :E7, "#{dir}/empty"
  autoload :E8, "#{dir}/empty"
  File.write("#{dir}/empty.rb", "")
  t { require "#{dir}/empty" }
  t { module E7; end; :defined }
  t { E8 }
  t { module E8; end; :defined }
end
