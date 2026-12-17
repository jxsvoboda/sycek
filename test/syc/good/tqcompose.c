/*
 * When we declare and then define a function, this will compose
 * types in both declarations. Test that qualifier is transferred over
 * during composition by passing the argument to another function.
 */

void bar_c(const char **);
void foo_c(const char **);

void foo_c(const char **r)
{
	bar_c(r);
}

void bar_v(volatile char **);
void foo_v(volatile char **);

void foo_v(volatile char **r)
{
	bar_v(r);
}
