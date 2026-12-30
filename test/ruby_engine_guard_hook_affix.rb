module Installer
  def self.included(base)
    base.define_method("end_with?") { |suffix| true }
    base.define_method(:start_with?) { |prefix| true }
  end
end
String.include(Installer)
if RUBY_ENGINE.start_with?("__never__")
  p :installed
else
  p :builtin
end
if RUBY_ENGINE.end_with?("__never__")
  p :suffix
else
  p :builtin
end
