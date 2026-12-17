# No direct ENV lookup here. The mixed receiver alone must keep to_str.
class EnvKey
  def to_str
    GC.start
    "SPINEL_BOXED_VALUES_AT"
  end
end
ENV["SPINEL_BOXED_VALUES_AT"] = "env"
receiver = [ENV, {}][ARGV.size]
p receiver.values_at(EnvKey.new)
p receiver.values_at(*(receiver = {"SPINEL_BOXED_VALUES_AT" => "hash"}; ["SPINEL_BOXED_VALUES_AT"]))
p receiver.values_at("SPINEL_BOXED_VALUES_AT")
ENV.delete("SPINEL_BOXED_VALUES_AT")
p receiver.values_at((puts "key"; "SPINEL_BOXED_VALUES_AT"), &(puts "block"; nil))
p receiver.values_at(&(puts "empty"; nil))
