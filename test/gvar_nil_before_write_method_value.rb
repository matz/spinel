# A method answering an Integer global no write has reached yet answers nil
def aw = $a &&= 4
p aw
def rd = $r
p rd
$r = 3 if ARGV.size > 3
p rd
$c = 1 if ARGV.size > 3
def cr
  $c
end
p cr
$c = 2
p cr
