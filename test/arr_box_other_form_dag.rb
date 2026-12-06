# Branching local DAG and captured define_method local in arr_box_other_form:
# verifies RBS-seeded Array returns stay accurate and match CRuby.

# @rbs () -> Array[Integer]
def poly_diamond
  a0 = ARGV.size == 0 ? [1, 2] : "none"
  a1 = a0; a1 = a0; a1 = a0
  a2 = a1; a2 = a1; a2 = a1
  a3 = a2; a3 = a2; a3 = a2
  a4 = a3; a4 = a3; a4 = a3
  a5 = a4; a5 = a4; a5 = a4
  a6 = a5; a6 = a5; a6 = a5
  a7 = a6; a7 = a6; a7 = a6
  a8 = a7; a8 = a7; a8 = a7
  a9 = a8; a9 = a8; a9 = a8
  a10 = a9; a10 = a9; a10 = a9
  a10
end

class CapturedSeed
  def self.install
    shared = ARGV.size == 0 ? [10, 20] : [1.5, 2.5]
    define_method(:fetch) do
      local = shared
      local = shared
      local
    end
  end
  install
end

# @rbs () -> Array[Integer]
def read_captured
  CapturedSeed.new.fetch
end

p poly_diamond
p read_captured
