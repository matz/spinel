module Zz
  def respond_to?(s, *) = s == :zz || super
end

class Object
  include Zz
end

class Probe
  def ask_zz = respond_to?(:zz)
  def ask_no = respond_to?(:nothing_here)
  def ask(n) = respond_to?(n)
end

class Inc
  include Zz
  def ask(n) = respond_to?(n)
end

class Base
  def respond_to?(s, *) = s == :yy || super
end

class Sub < Base
  def ask(n) = respond_to?(n)
end

class Plain
  def ask(n) = respond_to?(n)
end

pr = Probe.new
p pr.ask_zz, pr.ask_no, pr.ask(:zz), pr.ask(:nothing_here)
p Inc.new.ask(:zz), Sub.new.ask(:yy), Sub.new.ask(:zz), Plain.new.ask(:zz)
