# public_method on a class value held in a box raises CRuby's NameError for
# a class method that is there but private (private_class_method), and for
# a Kernel private method, naming the singleton class; an object of the
# class names its class, and a module value names Module.
class BcpBase
  def self.pub = 1
  private_class_method def self.hid = 2
end
class BcpKid < BcpBase; end
def try
  p yield
rescue NameError => e
  p e.message
end
[0, 1, 2, 3].each do |i|
  k = [BcpKid, BcpBase, Comparable, BcpBase.new][i]
  try { k.public_method(:pub).name }
  try { k.public_method(:hid).name }
  try { k.method(:hid).name }
  try { k.public_method(:puts).name }
  try { k.method(:puts).name }
end
p [BcpKid, BcpBase][ARGV.size].method(:hid).call
