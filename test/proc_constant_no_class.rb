# A constant holding a Proc is no class, so a class of the same name that
# defines a comparison is not a reopened String, and guards still fold
# (msgpack: `Packer = lambda { ... }` in time.rb beside Packer#empty?).
class Packer
  def empty? = true
end

class Buffer
  def empty? = true
end

class Factory
  def empty? = true
end

class Unpacker
  def empty? = true
end

class Stream
  def empty? = true
end

module Stamp
  Packer = lambda { |t| t }
  Buffer = Kernel.lambda { |t| t }
  Factory = proc { |t| t }
  Unpacker = Kernel.proc { |t| t }
  Stream = Proc.new { |t| t }
end

class Pool
  if Gem::Version.new(RUBY_VERSION) < Gem::Version.new("2.0")
    def with = 1
  end

  def size = 2
end

def ask(object, name) = object.respond_to?(name)

p ask(Pool.new, :with), ask(Pool.new, :size)
p Stamp::Packer.call(Packer.new.empty?), Stamp::Buffer.call(Buffer.new.empty?), Stamp::Factory.call(Factory.new.empty?), Stamp::Unpacker.call(Unpacker.new.empty?), Stamp::Stream.call(Stream.new.empty?)
