# A program's own `load`, defined below the call: the file the path names is
# not one of the program's, and is not read.
def run = load("#{__dir__}/load_own_unread_file/zz_broken.rb")
def load(path) = "own #{File.basename(path)}"
p run, load("#{__dir__}/load_own_unread_file/zz_broken.rb")
