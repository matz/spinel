def check_err
  yield
  p :no_error
rescue ArgumentError => e
  p [e.class, e.message]
end

check_err { [1, 2, 3].each_slice(0).map { |s| s } }
check_err { [1, 2, 3].each_slice(-2).map { |s| s } }
check_err { [1, 2, 3].each_cons(0).map { |s| s } }
check_err { [1, 2, 3].each_cons(-1).map { |s| s } }
check_err { [1, 2, 3].each_cons(0).with_index.map { |s, i| [s, i] } }
check_err { [1, 2, 3].each_cons(-1).with_index(1).map { |s, i| [s, i] } }
check_err { (1..3).each_slice(0).map { |s| s } }
check_err { (1..3).each_cons(0).map { |s| s } }

p [1, 2, 3, 4].each_slice(2).map { |a, b| a + b }
p [1, 2, 3, 4].each_cons(2).map { |a, b| a + b }
p [1, 2, 3].each_cons(2).with_index(10).map { |s, i| [s, i] }
