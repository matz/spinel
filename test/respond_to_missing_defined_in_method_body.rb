# respond_to? asks a respond_to_missing? that a method body defines (a
# class_eval's block in a method, as Active Support's string_inquirer_test.rb
# does, restoring it in an ensure): from where that def has run, and not
# before. The def stays private, as CRuby makes respond_to_missing?. A
# subclass's own respond_to_missing? answers beside it.
class Probe; end

class Installer
  def go
    p Probe.new.respond_to?(:bar)
    Probe.class_eval do
      def respond_to_missing?(name, include_private = false) = (name == :bar) || super
    end
    p Probe.new.respond_to?(:bar), Probe.new.respond_to?(:qux)
  ensure
    Probe.class_eval do
      def respond_to_missing?(name, include_private = false) = super
    end
  end
end

Installer.new.go
p Probe.new.respond_to?(:bar)
Installer.new.go

class Ghost
  def method_missing(name, *args) = name == :bar ? :from_missing : super
end

class Setup
  def self.install
    Ghost.class_eval do
      def respond_to_missing?(name, include_private = false) = (name == :bar) || super
    end
  end
end

g = Ghost.new
p g.respond_to?(:bar), g.respond_to?(:respond_to_missing?), g.respond_to?(:respond_to_missing?, true)
p Ghost.private_method_defined?(:respond_to_missing?), Ghost.public_method_defined?(:respond_to_missing?)
Setup.install
p g.respond_to?(:bar), g.respond_to?(:qux), g.respond_to?(:respond_to_missing?), g.respond_to?(:respond_to_missing?, true)
p Ghost.private_method_defined?(:respond_to_missing?), Ghost.public_method_defined?(:respond_to_missing?)
p g.bar
p((g.respond_to_missing?(:bar) rescue $!.class))
p Ghost.private_instance_methods(false).include?(:respond_to_missing?)

# a subclass's own respond_to_missing?, in its class body, beside the
# superclass's that a method body defines
class Base; end
class Leaf < Base
  private def respond_to_missing?(name, include_private = false) = name.end_with?("?") || super
end
class Patcher
  def go
    Base.class_eval do
      def respond_to_missing?(name, include_private = false) = (name == :bar) || super
    end
    p Base.new.respond_to?(:bar), Leaf.new.respond_to?(:bar), Leaf.new.respond_to?(:x?)
  end
end
p Leaf.new.respond_to?(:x?), Leaf.new.respond_to?(:bar)
Patcher.new.go
p Leaf.new.respond_to?(:y?), Base.new.respond_to?(:qux)
