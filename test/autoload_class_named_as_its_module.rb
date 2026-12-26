# A class header `class App < Base` in module App names App::App, not the
# module App around it: a module's autoload of :App loads where the module
# registered it, after the autoload of :Base it needs, as CRuby does
module App
  autoload :Base, File.expand_path("autoload_class_named_as_its_module/base", __dir__)
  autoload :App, File.expand_path("autoload_class_named_as_its_module/child", __dir__)
end
p App::App.superclass

# the same a module deeper
module Outer
  module Kit
    autoload :Core, File.expand_path("autoload_class_named_as_its_module/outer_base", __dir__)
    autoload :Kit, File.expand_path("autoload_class_named_as_its_module/outer_child", __dir__)
  end
end
p Outer::Kit::Kit.superclass

# a top-level header of the name an autoload on main registered reaches it:
# the file loads ahead of the reopening
autoload :Reopened, File.expand_path("autoload_class_named_as_its_module/reopened", __dir__)
class Reopened
  def hi = :reopened
end
p Reopened.new.hi, Reopened::LOADED
