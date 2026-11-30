# IO#gets sets $_, as in CRuby (this prints the line twice). It used to be
# refused: the builtin wrote no $_, which would have read nil.
s = $stdin.gets
p s, $_
