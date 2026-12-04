# A method whose constant read autoloads a file runs that file's code, which
# can change an array a caller's loop holds: its call keeps the loop's array
# headers out of the cache. `touch`'s first call loads the file that empties
# $a, so a[1] and a[2] are nil after it.
autoload :Emptied, File.join(__dir__, "hc_user_call_autoload", "emptied.rb")
$a = [1, 2, 3]

def touch = Emptied

def run(a)
  s = 0
  i = 0
  while i < 3
    v = a[i]
    s += v ? v : 100
    touch
    i += 1
  end
  s
end

p run($a)
p $a
