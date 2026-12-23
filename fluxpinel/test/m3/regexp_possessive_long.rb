# A possessive or atomic loop of one character runs over long text.
text = "," * 100_000
p text.match?(/\A\D*+x/), text.match?(/\A\D++\z/), text.match?(/\A(?>[^x]*)\z/), text.match?(/\A(?>[,a]+)x/)
p ("$" + text + ".11!").match?(/^-?\D*+[\d,]+\.\d{2}$/)
p ("é" * 50_000)[/\A\W*+/].size, ("é" * 50_000 + "x")[/[^x]++x/].size

p "aab"[/a*+b/], "aab"[/a*+ab/], "aab"[/a++b/], "b"[/a++b/], "aa"[/(?>a+)a/], "a\nb"[/.*+/], "a\nb"[/.*+/m]
p "foo123"[/[a-z]++\d++/], "$1,234.50"[/\A\D*+[\d,]+\.\d{2}\z/], "x1".sub(/\w*+/, "-"), "aXbX".scan(/[^X]*+X/)
p "ab" =~ /b++/, "\xff\xffa".b[/[^a]*+a/n], "日本x"[/\p{Han}++x/], "日日x"[/日*+x/]
