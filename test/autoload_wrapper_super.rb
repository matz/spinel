# A `def autoload` of the program whose body calls super wraps the
# registration: a call it takes still registers the constant, with the file
# the call names.
module AwLazy
  def autoload(name, path)
    super(name, path)
  end
end
module AwHolder
  extend AwLazy
  autoload :Thing, File.join(__dir__, "autoload_wrapper_super", "thing")
end
p AwHolder::Thing.new.hi

class AwKlass
  def self.autoload(name, path) = super
  autoload :Other, File.join(__dir__, "autoload_wrapper_super", "other")
end
p AwKlass::Other

def autoload(name, path) = super
autoload :AwTop, File.join(__dir__, "autoload_wrapper_super", "top")
p AwTop
