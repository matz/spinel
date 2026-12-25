# An override of start on a class that a nested name or a constant calls
# Thread leaves the builtin Thread.start in place.
module App
  class App::Thread; define_singleton_method(:start) { |*a| :own }; end
end
p App::Thread.start
module Lib
  class Other; end
  Thread = Other
  Thread.define_singleton_method(:start) { |*a| :other }
end
p Thread.start { 5 }.value
