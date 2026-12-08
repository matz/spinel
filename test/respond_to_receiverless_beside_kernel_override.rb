module Kernel
  def respond_to?(s, *) = s == :zz || s == :hi
end

class Probe
  def ask_zz = respond_to?(:zz)
  def ask_hi = respond_to?(:hi)
  def ask_no = respond_to?(:nothing_here)
  def ask(n) = respond_to?(n)
end

pr = Probe.new
p pr.ask_zz, pr.ask_hi, pr.ask_no, pr.ask(:zz), pr.ask(:nothing_here)
