# select!, reject!, delete_if, uniq, uniq! and each_with_index's walks over a
# block parameter that a nested block assigns a value of another kind: the
# parameter holds either, boxed, and the walks keep the elements themselves.
a = ["a", "b"]; a.select! { |x| [1].each { x = 5 } if x == "b"; x == 5 }; p a
a = [1, 2]; a.select! { |x| [1].each { x = "s" } if x == 2; x == "s" }; p a
a = ["a", "b"]; a.reject! { |x| [1].each { x = 5 } if x == "b"; x == 5 }; p a
a = [1.5, 2.5]; a.delete_if { |x| [1].each { x = nil } if x > 2; x.nil? }; p a
p ["a", "b"].uniq { |x| [1].each { x = 5 } if x == "b"; x }
p [1, 2, 3].uniq { |x| [1].each { x = "s" } if x > 1; x }
a = ["a", "b", "c"]; a.uniq! { |x| [1].each { x = 5 } if x != "a"; x }; p a
p [1.5, 2.5].uniq { |x| [1].each { x = nil } if x > 2; x }
p ["a", "b"].each_with_index.map { |x, i| [1].each { x = 5 } if i == 1; x }
p [1, 2].each_with_index.map { |x, i| [1].each { x = "s" } if i == 1; x }
p ["a", "b"].each_with_index.select { |x, i| [1].each { x = 5 } if i == 1; x == 5 }
p ["a", "b"].each_with_index.count { |x, i| [1].each { x = 5 } if i == 1; x == 5 }
