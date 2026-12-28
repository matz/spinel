# require in a method that takes the name loads the libraries its callers name, through a wrapper of it and a word loop
module Lib
  def self.lib(n) = load_it(n)
  def self.load_it(name)
    path = "#{name}"
    require path
  end
  def self.try(name)
    require name
    true
  rescue LoadError
    false
  end
end
Lib.lib("shellwords")
p Shellwords.split("a 'b c'")
%w[abbrev optparse].each { |n| p Lib.try(n) }
p Lib.try("no_such_library_here")
p OptionParser.new.class
