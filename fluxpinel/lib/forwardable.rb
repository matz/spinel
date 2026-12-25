# forwardable.rb -- Forwardable and SingleForwardable, in Ruby.
#
# spinel writes the forwarding methods of def_delegator and its kin at
# compile time, and its package is a stub. Fluxpinel defines them when the
# program calls the declarations. An accessor is an instance variable (:@a),
# a method (:items), or any code: a constant, a global, "@a.first(2)". Its
# value is read at each call.

module Forwardable
  # The method ali, a call of method on the target that the accessor gives.
  # As in CRuby, the code of an accessor has the constants and the class
  # variables that Forwardable sees, and the name of a method that owner has
  # is its call.
  def self.__fx_define(mod, owner, accessor, method, ali)
    name = accessor.to_s
    if name == "self"
      mod.define_method(ali) { |*args, **kw, &blk| __send__(method, *args, **kw, &blk) }
    elsif name.match?(/\A@[A-Za-z_]\w*\z/) && mod.method_defined?(:instance_variable_get)
      mod.define_method(ali) { |*args, **kw, &blk| instance_variable_get(name).__send__(method, *args, **kw, &blk) }
    elsif Module === owner ? owner.method_defined?(name) || owner.private_method_defined?(name) : owner.respond_to?(name, true)
      mod.define_method(ali) { |*args, **kw, &blk| __send__(name).__send__(method, *args, **kw, &blk) }
    else
      @code = "proc { #{name}\n}"
      target = __fx_code
      mod.define_method(ali) { |*args, **kw, &blk| EXEC.bind_call(self, &target).__send__(method, *args, **kw, &blk) }
    end
  end

  # (a class can have an instance_exec of its own)
  EXEC = BasicObject.instance_method(:instance_exec)
  private_constant :EXEC

  # The accessor sees no local variable of the methods here.
  def self.__fx_code
    module_eval(@code)
  end

  def self.__fx_names(methods)
    (methods.is_a?(Array) ? methods : [methods]).reject do |m|
      m.to_s == "__send__" || m.to_s == "__id__"
    end
  end

  def instance_delegate(hash)
    hash.each do |methods, accessor|
      Forwardable.__fx_names(methods).each { |m| def_instance_delegator(accessor, m) }
    end
  end
  alias delegate instance_delegate

  def def_instance_delegators(accessor, *methods)
    Forwardable.__fx_names(methods).each { |m| def_instance_delegator(accessor, m) }
    methods
  end
  alias def_delegators def_instance_delegators

  def def_instance_delegator(accessor, method, ali = method)
    method = method.to_sym
    ali = ali.to_sym
    # an object that extends Forwardable takes the method alone
    mod = Module === self ? self : self.singleton_class
    Forwardable.__fx_define(mod, self, accessor, method, ali)
    ali
  end
  alias def_delegator def_instance_delegator
end

module SingleForwardable
  def single_delegate(hash)
    hash.each do |methods, accessor|
      Forwardable.__fx_names(methods).each { |m| def_single_delegator(accessor, m) }
    end
  end
  alias delegate single_delegate

  def def_single_delegators(accessor, *methods)
    Forwardable.__fx_names(methods).each { |m| def_single_delegator(accessor, m) }
    methods
  end
  alias def_delegators def_single_delegators

  def def_single_delegator(accessor, method, ali = method)
    method = method.to_sym
    ali = ali.to_sym
    Forwardable.__fx_define(singleton_class, singleton_class, accessor, method, ali)
    ali
  end
  alias def_delegator def_single_delegator
end
