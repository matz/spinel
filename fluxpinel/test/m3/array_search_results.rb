values = [1, 3, 5, 7]
p values.bsearch { |v| v >= 4 }, values.bsearch_index { |v| v >= 4 }
p values.bsearch { |v| 3 <=> v }, values.bsearch_index { |v| 7.0 - v }
p values.bsearch { 0r }, values.bsearch { 2**70 }, values.bsearch { nil }
p values.bsearch_index { false }, values.bsearch { break :stop }

answer = Object.new
def answer.==(other) = true
[answer, Float::NAN].each do |v|
  [:bsearch, :bsearch_index].each do |method|
    begin
      p values.send(method) { v }
    rescue TypeError, ArgumentError => e
      p [e.class, e.message]
    end
  end
end

def values.bsearch_index = raise("unexpected bsearch_index")
def values.[](i) = raise("unexpected []")
p values.bsearch { |v| v >= 4 }

a = [1, 2, 3, 4, 5, 6, 7]
p a.bsearch { |v| [true, 1, -1][v % 3] }
p a.bsearch_index { |v| [true, 1, -1][v % 3] }
p a.bsearch.each { |v| v >= 4 }
p a.bsearch_index.each { |v| v >= 4 }
