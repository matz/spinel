p $LOAD_PATH.empty?
x = $:
p x.class
$: << "/no_such_dir/zz"
p $LOAD_PATH.last
