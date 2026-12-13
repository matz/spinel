# spinel: gc-stress
# A yielding method of an Object or Array reopening, called with no block
# on false, on an object of a program class, or through a send's arm on an
# Array subclass's object, runs the method.
class Object
  def try_send(*args, &block) = public_send(*args, &block)

  def try(*args, &block)
    public_send(*args, &block) if respond_to?(args.first)
  end

  def twice = block_given? ? yield(2) : 0
end

class Array
  def extract_all
    return to_enum(:extract_all) unless block_given?

    []
  end
end

class Error
end

class Inq < Array
end

p false.try_send(:frozen?)
p Error.new.try(:frozen?)
p Error.new.twice
p Error.new.twice { |x| x * 3 }
names = %i[empty? size]
p names.map { |n| Inq.new([1]).public_send(n) }
