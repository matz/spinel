# A program that defines its own block_given? keeps calling it from a proc
# or lambda literal, as it does outside one.
class K
  def block_given?
    :custom
  end

  def run
    pr = proc { block_given? }
    pr.call
  end
end
p K.new.run
p K.new.run {}
