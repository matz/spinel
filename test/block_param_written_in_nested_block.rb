# A map, select or other iteration's block parameter that a nested block
# assigns a value of another kind: the parameter holds either, boxed.
p ["a"].map { |x| ARGV.each { x = 5 }; x.upcase }
p ["a"].select { |x| ARGV.each { x = 5 }; x.empty? }
p ["0", "a"].select { |ch| ARGV.each { ch = [1] }; ch =~ /\d/ }
p [1].map { |x| ARGV.each { x = "s" }; x + 1 }
p ["a", "b"].map { |x| [1].each { x = 5 } if x == "b"; x }
p ["a", "b"].reject { |x| [1].each { x = nil } if x == "b"; x.nil? }
p [1, 2, 3].select { |x| [0].each { x = "s" } if x == 2; x.is_a?(String) }
p ["a", "b"].find { |x| [1].each { x = 5 } if x == "b"; x == 5 }
p [1.5, 2.5].map { |x| [1].each { x = :sym } if x > 2; x }
p ["a", "b"].count { |x| [1].each { x = 5 } if x == "b"; x == 5 }
p ["a", "b"].sum(0) { |x| [1].each { x = 5 } if x == "b"; x.is_a?(Integer) ? x : 1 }
