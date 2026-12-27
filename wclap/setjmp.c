/* The processors know their knobs and dialogs, so JUCE's PNG and JPEG readers get into module.wasm. They need setjmp,
   which this module hasn't got. No picture is ever read here: only ui.wasm has an editor. */
int setjmp (void* environment)
{
    (void) environment;
    return 0;
}

_Noreturn void longjmp (void* environment, int value)
{
    (void) environment;
    (void) value;
    __builtin_trap();
}
