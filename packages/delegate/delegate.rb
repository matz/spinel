# frozen_string_literal: true
# = delegate -- Support for the Delegation Pattern
#
# Documentation by James Edward Gray II and Gavin Sinclair

##
# This library provides three different ways to delegate method calls to an
# object.  The easiest to use is SimpleDelegator.  Pass an object to the
# constructor and all methods supported by the object will be delegated.  This
# object can be changed later.
#
# (spinel: `class X < DelegateClass(Y)` is written out by the compiler, as a
# Delegator subclass of Y's delegating methods: desugar_delegate_class_superclass.
# `X = DelegateClass(Y)` and DelegateClass in any other place are not taken.)
#
# Going a step further, the top level DelegateClass method allows you to easily
# setup delegation through class inheritance.  This is considerably more
# flexible and thus probably the most common use for this library.
#
# Finally, if you need full control over the delegation scheme, you can inherit
# from the abstract class Delegator and customize as needed.  (If you find
# yourself needing this control, have a look at Forwardable which is also in
# the standard library.  It may suit your needs better.)
#
# SimpleDelegator's implementation serves as a nice example of the use of
# Delegator:
#
#   require 'delegate'
#
#   class SimpleDelegator < Delegator
#     def __getobj__
#       @delegate_sd_obj # return object we are delegating to, required
#     end
#
#     def __setobj__(obj)
#       @delegate_sd_obj = obj # change delegation object,
#                              # a feature we're providing
#     end
#   end
#
# == Notes
#
# Be advised, RDoc will not detect delegated methods.
#
class Delegator < BasicObject
  # The version string
  VERSION = "0.6.1"

  # spinel: ::Kernel itself where 0.6.1 includes a ::Kernel.dup with most methods undefined (a module computed at load time)
  include ::Kernel
  # spinel: __raise__ defined where 0.6.1 aliases it inside the Kernel copy
  private def __raise__(klass, message) = ::Kernel.raise(klass, message)
  # spinel: the delegator's own public methods, written out where 0.6.1 reads
  # them from Kernel's (`super` in #methods and #public_methods)
  OWN_PUBLIC_METHODS = [:__getobj__, :__setobj__, :method_missing, :respond_to?,
                        :==, :!=, :eql?, :hash, :!, :methods, :public_methods,
                        :protected_methods, :private_methods, :freeze, :frozen?].freeze
  private_constant :OWN_PUBLIC_METHODS

  # :stopdoc:
  def self.const_missing(n)
    ::Object.const_get(n)
  end
  # :startdoc:

  ##
  # :method: raise
  # Use #__raise__ if your Delegator does not have a object to delegate the
  # #raise method call.
  #

  #
  # Pass in the _obj_ to delegate method calls to.  All methods supported by
  # _obj_ will be delegated to.
  #
  def initialize(obj)
    __setobj__(obj)
  end

  #
  # Handles the magic of delegation through +__getobj__+.
  #
  # spinel: keywords are taken as **kw and passed on as keywords, where 0.6.1
  # marks the method ruby2_keywords
  def method_missing(m, *args, **kw, &block)
    r = true
    target = self.__getobj__ {r = false}

    if r && target_respond_to?(target, m, false)
      target.__send__(m, *args, **kw, &block)
    # spinel: no Kernel.instance_method(m).bind_call(self, ...) fallback (an
    # UnboundMethod bound at run time): a name the target lacks raises
    else
      super(m, *args, **kw, &block)
    end
  end

  #
  # Checks for a method provided by this the delegate object by forwarding the
  # call through +__getobj__+.
  #
  def respond_to_missing?(m, include_private)
    r = true
    target = self.__getobj__ {r = false}
    r &&= target_respond_to?(target, m, include_private)
    if r && include_private && !target_respond_to?(target, m, false)
      # spinel: no uplevel: (Spinel keeps no caller locations for warn)
      warn "delegator does not forward private method \##{m}"
      return false
    end
    r
  end

  # spinel: the target's own respond_to? where 0.6.1 binds Kernel#respond_to? to a BasicObject target (UnboundMethod#bind_call)
  private def target_respond_to?(target, m, include_private)
    target.respond_to?(m, include_private)
  end

  #
  # Returns the methods available to this delegate object as the union
  # of this object's and +__getobj__+ methods.
  #
  def methods(all=true)
    __getobj__.methods(all) | OWN_PUBLIC_METHODS # spinel: not `| super`
  end

  #
  # Returns the methods available to this delegate object as the union
  # of this object's and +__getobj__+ public methods.
  #
  def public_methods(all=true)
    __getobj__.public_methods(all) | OWN_PUBLIC_METHODS # spinel: not `| super`
  end

  #
  # Returns the methods available to this delegate object as the union
  # of this object's and +__getobj__+ protected methods.
  #
  def protected_methods(all=true)
    __getobj__.protected_methods(all) # spinel: not `| super` (a delegator has no protected methods of its own)
  end

  # Note: no need to specialize private_methods, since they are not forwarded
  # spinel: defined (0.6.1 has Kernel's): the delegator's own private methods
  def private_methods(all=true)
    [:__raise__, :target_respond_to?, :initialize, :respond_to_missing?]
  end

  #
  # Returns true if two objects are considered of equal value.
  #
  def ==(obj)
    return true if obj.equal?(self)
    self.__getobj__ == obj
  end

  #
  # Returns true if two objects are not considered of equal value.
  #
  def !=(obj)
    return false if obj.equal?(self)
    __getobj__ != obj
  end

  #
  # Returns true if two objects are considered of equal value.
  #
  def eql?(obj)
    return true if obj.equal?(self)
    obj.eql?(__getobj__)
  end

  # spinel: the target's hash, to_s, inspect, !~, === and <=>, as 0.6.1
  # forwards them through method_missing (its Kernel copy has no such method;
  # ::Kernel's answer for the delegator itself). =~ stays undefined: a def
  # would make respond_to?(:=~) true for a target without one (Object has none
  # since 3.2), where 0.6.1 answers through the target. to_s and inspect call
  # __getobj__ once and are Kernel's when it yields (a target is not assigned
  # yet) or the target's method is private, as 0.6.1's method_missing does.
  def hash = __getobj__.hash
  def to_s
    r = true
    target = __getobj__ { r = false }
    r && target_respond_to?(target, :to_s, false) ? target.to_s : super
  end
  def inspect
    r = true
    target = __getobj__ { r = false }
    r && target_respond_to?(target, :inspect, false) ? target.inspect : super
  end
  def !~(other) = __getobj__ !~ other
  def ===(other) = __getobj__ === other
  def <=>(other) = __getobj__ <=> other

  #
  # Delegates ! to the +__getobj__+
  #
  def !
    !__getobj__
  end

  #
  # This method must be overridden by subclasses and should return the object
  # method calls are being delegated to.
  #
  def __getobj__
    __raise__ ::NotImplementedError, "need to define '__getobj__'"
  end

  #
  # This method must be overridden by subclasses and change the object delegate
  # to _obj_.
  #
  def __setobj__(obj)
    __raise__ ::NotImplementedError, "need to define '__setobj__'"
  end

  #
  # Serialization support for the object returned by +__getobj__+.
  #
  def marshal_dump
    ivars = instance_variables.reject {|var| /\A@delegate_/ =~ var}
    [
      :__v2__,
      ivars, ivars.map {|var| instance_variable_get(var)},
      __getobj__
    ]
  end

  #
  # Reinitializes delegation from a serialized object.
  #
  def marshal_load(data)
    version, vars, values, obj = data
    if version == :__v2__
      vars.each_with_index {|var, i| instance_variable_set(var, values[i])}
      __setobj__(obj)
    else
      __setobj__(data)
    end
  end

  def initialize_clone(obj, freeze: nil) # :nodoc:
    self.__setobj__(obj.__getobj__.clone(freeze: freeze))
  end
  def initialize_dup(obj) # :nodoc:
    self.__setobj__(obj.__getobj__.dup)
  end
  private :initialize_clone, :initialize_dup

  ##
  # :method: freeze
  # Freeze both the object returned by +__getobj__+ and self.
  #
  def freeze
    __getobj__.freeze
    super()
  end

  # spinel: no Delegator.public_api (0.6.1 records public_instance_methods for DelegateClass, whose class the compiler writes out)
end

##
# A concrete implementation of Delegator, this class provides the means to
# delegate all supported method calls to the object passed into the constructor
# and even to change the object being delegated to at a later time with
# #__setobj__.
#
#   class User
#     def born_on
#       Date.new(1989, 9, 10)
#     end
#   end
#
#   require 'delegate'
#
#   class UserDecorator < SimpleDelegator
#     def birth_year
#       born_on.year
#     end
#   end
#
#   decorated_user = UserDecorator.new(User.new)
#   decorated_user.birth_year  #=> 1989
#   decorated_user.__getobj__  #=> #<User: ...>
#
# A SimpleDelegator instance can take advantage of the fact that SimpleDelegator
# is a subclass of +Delegator+ to call <tt>super</tt> to have methods called on
# the object being delegated to.
#
#   class SuperArray < SimpleDelegator
#     def [](*args)
#       super + 1
#     end
#   end
#
#   SuperArray.new([1])[0]  #=> 2
#
# Here's a simple example that takes advantage of the fact that
# SimpleDelegator's delegation object can be changed at any time.
#
#   class Stats
#     def initialize
#       @source = SimpleDelegator.new([])
#     end
#
#     def stats(records)
#       @source.__setobj__(records)
#
#       "Elements:  #{@source.size}\n" +
#       " Non-Nil:  #{@source.compact.size}\n" +
#       "  Unique:  #{@source.uniq.size}\n"
#     end
#   end
#
#   s = Stats.new
#   puts s.stats(%w{James Edward Gray II})
#   puts
#   puts s.stats([1, 2, 3, nil, 4, 5, 1, 2])
#
# Prints:
#
#   Elements:  4
#    Non-Nil:  4
#     Unique:  4
#
#   Elements:  8
#    Non-Nil:  7
#     Unique:  6
#
class SimpleDelegator < Delegator
  # Returns the current object method calls are being delegated to.
  def __getobj__
    unless defined?(@delegate_sd_obj)
      return yield if block_given?
      __raise__ ::ArgumentError, "not delegated"
    end
    @delegate_sd_obj
  end

  #
  # Changes the delegate object to _obj_.
  #
  # It's important to note that this does *not* cause SimpleDelegator's methods
  # to change.  Because of this, you probably only want to change delegation
  # to objects of the same type as the original delegate.
  #
  # Here's an example of changing the delegation object.
  #
  #   names = SimpleDelegator.new(%w{James Edward Gray II})
  #   puts names[1]    # => Edward
  #   names.__setobj__(%w{Gavin Sinclair})
  #   puts names[1]    # => Sinclair
  #
  def __setobj__(obj)
    __raise__ ::ArgumentError, "cannot delegate to self" if self.equal?(obj)
    @delegate_sd_obj = obj
  end
end

def Delegator.delegating_block(mid) # :nodoc:
  lambda do |*args, **kw, &block|
    target = self.__getobj__
    target.__send__(mid, *args, **kw, &block)
  end # spinel: keywords as **kw, where 0.6.1 calls .ruby2_keywords on the proc
end

#
# The primary interface to this library.  Use to setup delegation when defining
# your class.
#
#   class MyClass < DelegateClass(ClassToDelegateTo) # Step 1
#     def initialize
#       super(obj_of_ClassToDelegateTo)              # Step 2
#     end
#   end
#
# or:
#
#   MyClass = DelegateClass(ClassToDelegateTo) do    # Step 1
#     def initialize
#       super(obj_of_ClassToDelegateTo)              # Step 2
#     end
#   end
#
# Here's a sample of use from Tempfile which is really a File object with a
# few special rules about storage location and when the File should be
# deleted.  That makes for an almost textbook perfect example of how to use
# delegation.
#
#   class Tempfile < DelegateClass(File)
#     # constant and class member data initialization...
#
#     def initialize(basename, tmpdir=Dir::tmpdir)
#       # build up file path/name in var tmpname...
#
#       @tmpfile = File.open(tmpname, File::RDWR|File::CREAT|File::EXCL, 0600)
#
#       # ...
#
#       super(@tmpfile)
#
#       # below this point, all methods of File are supported...
#     end
#
#     # ...
#   end
# spinel: DelegateClass(superclass) is left out -- it builds its class by evaluating
# generated source (class_eval of a String) and singleton methods calling super.
