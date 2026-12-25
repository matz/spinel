# pp.rb -- #pretty_print on the core classes and on Object, as the pp
# library of CRuby defines them.
#
# spinel's pp package lays out a core value in PP#pp_value and defines none
# of these methods, so a compiled program does not have them on each class.
# Fluxpinel loads this file after the package (src/load.c). A program can
# then call pretty_print and pretty_print_cycle on a core value, and
# PP#pp_value calls the pretty_print of each value, one that a subclass of
# a core class defines included.
class PP
  # the text of obj on one line
  def self.singleline_pp(obj, out = $stdout)
    q = new(String.new, 1 << 30)
    q.pp(obj)
    q.flush
    out << q.output
  end

  alias __pp_core pp_value
  alias __pp_core_cycle pp_cycle

  # a private pretty_print, or one that calls a missing method, gives the
  # short form, as CRuby's PP#pp does
  def pp_value(obj)
    obj.pretty_print(self)
  rescue NoMethodError
    return pp_basic(obj) unless Object === obj
    pp_short(obj, !Kernel.instance_method(:instance_variables).bind_call(obj).empty?)
  end

  # Kernel#to_s of obj, which bind_call does not give for a core subclass.
  # The object's own class, object_id and the like are not asked.
  def pp_short(obj, dots)
    klass = Kernel.instance_method(:class).bind_call(obj)
    head = Kernel.instance_method(:to_s).bind_call(obj)
    head = "#<#{klass}:0x%016x>" % Kernel.instance_method(:object_id).bind_call(obj) unless head.start_with?("#<#{klass}:0x")
    text(dots ? "#{head.chomp(">")} ...>" : head)
  end

  # A BasicObject takes no Kernel method, so its own to_s and inspect tell
  # the class and whether it has instance variables. "#{obj}" is empty for
  # an object of BasicObject itself.
  def pp_basic(obj)
    head = "#{obj}"
    full = "%p" % [obj]
    head = full.split(" @", 2).first.to_s unless head.start_with?("#<")
    raise NoMethodError unless head.start_with?("#<")
    open = head.chomp(">")
    text(full.start_with?("#{open} @") ? "#{open} ...>" : "#{open}>")
  rescue NoMethodError
    text("#<BasicObject:0x%016x>" % obj.__id__)
  end

  def pp_cycle(obj)
    obj.pretty_print_cycle(self)
  end

  # the object names what is shown, as in CRuby's PP#pp_object; the package
  # reads its instance variables itself
  def pp_object(obj)
    object_address_group(obj) {
      obj.pretty_print_instance_variables.each_with_index do |v, i|
        text "," if i > 0
        breakable
        v = v.to_s if Symbol === v
        text v
        text "="
        group(1) {
          breakable ""
          pp pp_named_value(obj, v)
        }
      end
    }
  end

  # instance_eval of a String keeps memory, so a variable is read directly,
  # past a method of the object's own
  def pp_named_value(obj, name)
    return obj.instance_eval(name) unless String === name && name.match?(/\A@(?![0-9])(?:[A-Za-z0-9_]|[^\x00-\x7f])+\z/)
    Kernel.instance_method(:instance_variable_get).bind_call(obj, name)
  end

  module ObjectMixin
    def pretty_print(q)
      # pp_object asks the hook, once; with no names it prints the address alone
      if q.pp_address(self)
        q.pp_object(self)
      else
        q.text(inspect)
      end
    end

    def pretty_print_cycle(q)
      q.__pp_core_cycle(self)
    end

    def pretty_print_instance_variables
      (respond_to?(:instance_variables_to_inspect) ? instance_variables_to_inspect : instance_variables).sort
    end
  end
end

class Object
  include PP::ObjectMixin
end

[Numeric, Symbol, TrueClass, FalseClass, NilClass, Module, Array, Hash, String, Range, Struct, Data].each do |c|
  c.class_eval do
    def pretty_print(q)
      q.__pp_core(self)
    end
  end
end

[Numeric, Symbol, TrueClass, FalseClass, NilClass, Module].each do |c|
  c.class_eval do
    def pretty_print_cycle(q)
      q.text(inspect)
    end
  end
end

class String
  def pretty_print_cycle(q)
    q.pp_short(self, true)
  end
end

class Range
  def pretty_print_cycle(q)
    q.pp_short(self, true)
  end
end

class Set
  def pretty_print_cycle(q)
    q.text(empty? ? "Set[]" : "Set[...]")
  end
end

class Data
  def pretty_print_cycle(q)
    q.text("#<data #{self.class.name}:...>")
  end
end
