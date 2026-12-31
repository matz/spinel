class Proxy
  def bare = conv(1)
  def bare_top = top(1)
end

class Plain
  def bare = conv(1)
end

module Kernel
  private

  def conv(object, opts = nil) = "kernel #{object.inspect} #{opts.inspect}"
end

def top(object) = "main #{object.inspect}"

def replace
  Object.class_eval do
    def conv(*args) = "object #{args}"
    def top(*args) = "object top #{args}"
    private :conv, :top
  end
end

def send_to(object, name, *args) = object.__send__(name, *args)

def report
  p Proxy.new.bare, Proxy.new.bare_top, Plain.new.bare
  [Proxy.new, Plain.new, 1, nil].each { |o| p o.__send__(:conv, 1), send_to(o, ARGV[0] || :conv, 1, 2) }
end

report
replace
report
