# spinel: gc-stress
class Array
  def probe(*args)
    GC.start
    yield self.first
  end
end

def receiver_element
  p :receiver
  42
end

def build_block
  p :block
  ->(n) { p n }
end

[receiver_element].probe(&build_block)
