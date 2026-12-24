def rd
  $_ = "inner"
  $_
end
$_ = "outer"
p rd
p $_
