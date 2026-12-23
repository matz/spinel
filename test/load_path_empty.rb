p $LOAD_PATH.empty?
x = $:
p x.class
$: << "/tmp/zz"
p $LOAD_PATH.last
