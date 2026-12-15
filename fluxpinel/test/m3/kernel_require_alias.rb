# an alias of Kernel#require calls require, and a require that is defined
# in Kernel calls the alias

module Kernel
  alias_method :orig_require, :require
  def require(path) = orig_require(path)
end

p require("set")
p require("set")
p require("json")
p Object.new.send(:require, "set")
begin
  require("no_such_lib_here")
rescue LoadError => e
  p e.message
end
