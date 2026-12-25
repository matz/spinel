# Hash, Array, Regexp and IO .try_convert: the object itself, its conversion
# method's answer, nil for nil or no method, TypeError for another kind.

class HashLike
  def to_hash = {a: 1}
end

class HashNil
  def to_hash = nil
end

class HashString
  def to_hash = "s"
end

class ArrayLike
  def to_ary = [1, 2]
end

class ArrayNil
  def to_ary = nil
end

class ArrayInt
  def to_ary = 3
end

class RegexpLike
  def to_regexp = /x/
end

class RegexpNil
  def to_regexp = nil
end

class RegexpString
  def to_regexp = "s"
end

class IOLike
  def to_io = $stdout
end

class IOInt
  def to_io = 3
end

class MethodMissingHash
  def method_missing(name, *args)
    name == :to_hash ? {m: 1} : super
  end

  def respond_to_missing?(name, include_private = false)
    name == :to_hash || super
  end
end

class MethodMissingArray
  def method_missing(name, *args)
    name == :to_ary ? [1] : super
  end
end

class MethodMissingNoRespond
  def method_missing(name, *args)
    name == :to_ary ? [1] : super
  end

  def respond_to_missing?(name, include_private = false)
    name == :to_ary
  end
end

class MethodMissingFalse
  def respond_to_missing?(name, include_private = false) = false

  def method_missing(name, *args)
    name == :to_hash ? {z: 1} : super
  end
end

class MethodMissingSuper
  def method_missing(name, *args) = super

  def respond_to_missing?(name, include_private = false) = name == :to_hash || super
end

class MethodMissingExplicit
  def method_missing(name, *args) = raise(NoMethodError.new("x", :to_hash))

  def respond_to_missing?(name, include_private = false) = name == :to_hash || super
end

class MethodMissingRaises
  def method_missing(name, *args)
    raise NoMethodError, "inner"
  end
end

class HiddenHash
  private def to_hash = {p: 1}
end

class StatConverter
  def to_io = File.stat(".")
end

class MissingNoMethod < NoMethodError
end

class MissingNoMethodRaiser
  def method_missing(name, *args)
    raise MissingNoMethod.new("x", :to_hash)
  end
end

class StringWithHash < String
  def to_hash = {x: 1}
end

class HashRespondFalse
  def to_hash = {h: 1}

  def respond_to?(name, include_all = false) = false
end

class HashRespondAllFalse
  def to_hash = {h: 3}

  def respond_to?(name, include_all = false) = include_all ? false : true
end

class RespondArityOneFalse
  def to_hash = {h: 1}

  def respond_to?(name) = false
end

class RespondArityOneTrue
  def to_hash = {h: 2}

  def respond_to?(name) = true
end

class RespondOptionalArg
  def to_hash = {h: 3}

  def respond_to?(name, all = false) = all ? false : true
end

class RespondSplat
  def to_hash = {h: 4}

  def respond_to?(*args) = args.size == 2 && args[1] == true ? false : true
end

class SingletonToHash
  def self.to_hash = {x: 1}
end

class SingletonToAry
  def self.to_ary = [7]
end

class SingletonToIO
  def self.to_io = $stdout
end

class SingletonToRegexp
  def self.to_regexp = /z/
end

def show(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

show("hash hash") { Hash.try_convert({x: 1}) }
show("hash object") { Hash.try_convert(HashLike.new) }
show("hash nil answer") { Hash.try_convert(HashNil.new) }
show("hash string answer") { Hash.try_convert(HashString.new) }
show("hash integer") { Hash.try_convert(3) }
show("hash nil") { Hash.try_convert(nil) }
show("hash private") { Hash.try_convert(HiddenHash.new) }
show("array array") { Array.try_convert([3]) }
show("array object") { Array.try_convert(ArrayLike.new) }
show("array nil answer") { Array.try_convert(ArrayNil.new) }
show("array integer answer") { Array.try_convert(ArrayInt.new) }
show("array string") { Array.try_convert("x") }
show("regexp regexp") { Regexp.try_convert(/a/) }
show("regexp object") { Regexp.try_convert(RegexpLike.new) }
show("regexp nil answer") { Regexp.try_convert(RegexpNil.new) }
show("regexp string answer") { Regexp.try_convert(RegexpString.new) }
show("regexp string") { Regexp.try_convert("a") }
show("io io") { IO.try_convert($stdout) }
show("io object") { IO.try_convert(IOLike.new).class }
show("io integer answer") { IO.try_convert(IOInt.new) }
show("io nil") { IO.try_convert(nil) }
show("io string") { IO.try_convert("x") }
show("hash method_missing") { Hash.try_convert(MethodMissingHash.new) }
show("array method_missing") { Array.try_convert(MethodMissingArray.new) }
show("array method_missing with respond_to_missing?") { Array.try_convert(MethodMissingNoRespond.new) }
show("hash respond_to_missing? false") { Hash.try_convert(MethodMissingFalse.new) }
show("hash method_missing raises NoMethodError") { Hash.try_convert(MethodMissingRaises.new) }
show("hash no argument") { Hash.try_convert }
show("array two arguments") { Array.try_convert([1], [2]) }
show("hash respond_to_missing? true, method_missing super") { Hash.try_convert(MethodMissingSuper.new) }
show("hash respond_to_missing? true, explicit NoMethodError") { Hash.try_convert(MethodMissingExplicit.new) }
show("io stat") { IO.try_convert(File.stat(".")) }
show("io to_io stat") { IO.try_convert(StatConverter.new) }
show("hash NoMethodError subclass") { Hash.try_convert(MissingNoMethodRaiser.new) }
show("hash string subclass") { Hash.try_convert(StringWithHash.new("q")) }
show("hash plain string") { Hash.try_convert("x") }
show("hash respond_to? false") { Hash.try_convert(HashRespondFalse.new) }
show("hash respond_to? with include_all false") { Hash.try_convert(HashRespondAllFalse.new) }
show("hash block") { Hash.try_convert({k: 1}) { 1 } }
show("array block") { Array.try_convert([1]) { 1 } }
show("io block") { IO.try_convert($stdout) { 1 } }
show("regexp block") { Regexp.try_convert(/a/) { 1 } }
show("regexp block nil") { Regexp.try_convert("a") { 1 } }
show("file try_convert stdout") { File.try_convert($stdout) }
show("file try_convert integer") { File.try_convert(3) }
show("file try_convert file") { File.try_convert(File.open(__FILE__)).class }
show("hash respond_to? arity one false") { Hash.try_convert(RespondArityOneFalse.new) }
show("hash respond_to? arity one true") { Hash.try_convert(RespondArityOneTrue.new) }
show("hash respond_to? optional argument") { Hash.try_convert(RespondOptionalArg.new) }
show("hash respond_to? splat") { Hash.try_convert(RespondSplat.new) }
show("hash class singleton to_hash") { Hash.try_convert(SingletonToHash) }
show("array class singleton to_ary") { Array.try_convert(SingletonToAry) }
show("io class singleton to_io") { IO.try_convert(SingletonToIO) }
show("regexp class singleton to_regexp") { Regexp.try_convert(SingletonToRegexp) }
show("hash identity") { h = {a: 1}; Hash.try_convert(h).equal?(h) }

class RtmOneArg
  def respond_to_missing?(name) = true
  def method_missing(name, *) = {one: 1}
end
show("hash respond_to_missing? one argument") { Hash.try_convert(RtmOneArg.new) }

class RtmOptionalArg
  def respond_to_missing?(name, priv = false) = true
  def method_missing(name, *) = {opt: 1}
end
show("hash respond_to_missing? optional argument") { Hash.try_convert(RtmOptionalArg.new) }

class RespondToAdvertised
  def respond_to?(name, all = false) = name == :to_hash || super
  def method_missing(name, *) = name == :to_hash ? super : nil
end
show("hash respond_to? true, method_missing super") { Hash.try_convert(RespondToAdvertised.new) }

class RespondToAdvertisedOnly
  def respond_to?(name, all = false) = name == :to_hash
  def method_missing(name, *) = super
end
show("hash respond_to? true only, method_missing super") { Hash.try_convert(RespondToAdvertisedOnly.new) }

class RespondToAdvertisedNil
  def respond_to?(name, all = false) = name == :to_hash
  def method_missing(name, *) = nil
end
show("hash respond_to? true, method_missing nil") { Hash.try_convert(RespondToAdvertisedNil.new) }

class NotAdvertisedSuper
  def method_missing(name, *) = super
end
show("hash method_missing super, not advertised") { Hash.try_convert(NotAdvertisedSuper.new) }

class ContraryRespondTo < RespondToAdvertisedOnly
  def respond_to_missing?(name, include_all) = false
end

show("hash respond_to? true, respond_to_missing? false") { Hash.try_convert(ContraryRespondTo.new) }
show("merge respond_to? true, method_missing super") { {}.merge(RespondToAdvertisedOnly.new) }
show("merge respond_to? true, respond_to_missing? false") { {}.merge(ContraryRespondTo.new) }
