# A method that reads a constant an autoload registered, called in a loop
# over an array: the read runs no code of the file (it loaded where the
# autoload registered it), and the loop reads every element.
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
