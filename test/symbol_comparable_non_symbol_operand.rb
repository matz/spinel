# Comparable on a Symbol: against another Symbol it orders by name, and
# against anything else (a String, a number, nil) the ordering operators,
# between? and clamp raise "comparison of Symbol with ... failed", as
# Symbol#<=> answers nil. clamp takes two bounds or a Range.
def try
  p yield
rescue ArgumentError, TypeError => e
  p [e.class, e.message]
end

try { :abc < "abd" }
try { :abc <= "abd" }
try { :abc > "abd" }
try { :abc >= "abd" }
try { :abc < 1 }
try { :abc >= 2.5 }
try { :abc < nil }
try { :abc < :abd }
try { :abc >= :abd }

try { :abc.between?("a", "b") }
try { :abc.between?(:a, "b") }
try { :abc.between?(:a, :b) }
try { :abc.between?(:abd, :b) }

try { :abd.clamp(:abc, :abe) }
try { :abz.clamp(:abc, :abe) }
try { :aaa.clamp(:abc, :abe) }
try { :abd.clamp(:b, :a) }
try { :abd.clamp("a", "b") }
try { :abd.clamp(1, 2) }
try { :abd.clamp(:abc..:abe) }
try { :abz.clamp(:abc..:abe) }
try { :abz.clamp(:abc..) }
try { :aaa.clamp(..:abe) }
try { :abd.clamp(:abc...:abe) }
try { :abd.clamp("a".."b") }

try { :abc <=> "abc" }
try { :abc == "abc" }
try { :abc != "abc" }

s = "mid".to_sym
lo = :low
hi = :top
try { s.clamp(lo, hi) }
try { s.clamp(hi, lo) }
try { s < "nid" }
try { s.between?(lo, hi) }
try { [:b, :c, :a].max }
try { [:b, :c, :a].sort }
try { [:b, :c, :a].minmax }

blo = [:abc, 1][0]
bhi = [:abe, "x"][0]
bstr = ["abe", :x][0]
try { :abd.clamp(blo, bhi) }
try { :abz.clamp(blo, bhi) }
try { :abd.clamp(blo, bstr) }
try { :abd.clamp(nil, bhi) }
try { :abz.clamp([(:abc..:abe), 1][0]) }
try { :abd.clamp([nil, 1][0]) }
