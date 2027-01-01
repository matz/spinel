class Proxy
  def method_missing(name, *args, &block) = [:missing, name, args]
  def respond_to_missing?(*) = true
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

def report
  p Proxy.new.bare, Proxy.new.bare_top, Plain.new.bare
end

report
replace
report
