# ENV used as a value, beside a method a reopened Hash calls filter_map in:
# the call a value that is no Enumerable would take only raises, and its C
# has to have the type of the other arm.
class Loader
  def proxy(env = ENV) = env.key?("SPINEL_NO_SUCH_PROXY")
end

class Hash
  def pairs
    filter_map { |k, v| "#{k}=#{v}" unless v.nil? }.join("&")
  end

  def keys_set
    found = filter_map do |k, v|
      next if v.nil?
      k
    end
    found.sort!
    found.join(",")
  end
end

p Loader.new.proxy
p({ "b" => 1, "a" => nil, "c" => "d" }.pairs)
p({ "b" => 1, "a" => nil, "c" => "d" }.keys_set)
