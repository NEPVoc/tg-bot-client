import { memo, useEffect, useRef, useState } from '../../lib/teact/teact';
import { getActions, withGlobal } from '../../global';

import type { GlobalState } from '../../global/types';

import { loadBotApiCredentials } from '../../util/botCredentials';
import { IS_TOUCH_ENV } from '../../util/browser/windowEnvironment';

import useLang from '../../hooks/useLang';
import useLastCallback from '../../hooks/useLastCallback';

import Button from '../ui/Button';
import InputText from '../ui/InputText';
import Loading from '../ui/Loading';

type StateProps = {
  auth: GlobalState['auth'];
};

const BOT_TOKEN_PATTERN = /^\d+:[A-Za-z0-9_-]{20,}$/;
const API_ID_PATTERN = /^\d+$/;
const API_HASH_PATTERN = /^[a-fA-F0-9]{32}$/;

const AuthBotToken = ({ auth }: StateProps) => {
  const {
    setAuthBotToken,
    clearAuthErrorKey,
  } = getActions();

  const {
    state,
    isLoading: authIsLoading,
    errorKey,
  } = auth;

  const lang = useLang();
  const inputRef = useRef<HTMLInputElement>();

  const savedCredentials = useRef(loadBotApiCredentials()).current;
  const [token, setToken] = useState('');
  const [apiId, setApiId] = useState(savedCredentials ? String(savedCredentials.apiId) : '');
  const [apiHash, setApiHash] = useState(savedCredentials?.apiHash || '');

  useEffect(() => {
    if (!IS_TOUCH_ENV) {
      inputRef.current!.focus();
    }
  }, []);

  const handleTokenChange = useLastCallback((e: React.ChangeEvent<HTMLInputElement>) => {
    setToken(e.target.value.trim());
    if (errorKey) clearAuthErrorKey();
  });

  const handleApiIdChange = useLastCallback((e: React.ChangeEvent<HTMLInputElement>) => {
    setApiId(e.target.value.trim());
    if (errorKey) clearAuthErrorKey();
  });

  const handleApiHashChange = useLastCallback((e: React.ChangeEvent<HTMLInputElement>) => {
    setApiHash(e.target.value.trim());
    if (errorKey) clearAuthErrorKey();
  });

  const canSubmit = BOT_TOKEN_PATTERN.test(token)
    && API_ID_PATTERN.test(apiId)
    && Number(apiId) > 0
    && API_HASH_PATTERN.test(apiHash);

  function handleSubmit(event: React.FormEvent<HTMLFormElement>) {
    event.preventDefault();

    if (!canSubmit || authIsLoading) {
      return;
    }

    setAuthBotToken({ token, apiId: Number(apiId), apiHash });
  }

  const isAuthReady = state === 'authorizationStateWaitBotToken';

  return (
    <div id="auth-bot-token-form" className="custom-scroll">
      <div className="auth-form">
        <div id="logo" />
        <h1>{lang('AuthTitle')}</h1>
        <p className="note">{lang('LoginBotTokenDescription')}</p>
        <form className="form" action="" onSubmit={handleSubmit}>
          <InputText
            ref={inputRef}
            id="sign-in-bot-token"
            label={lang('LoginBotTokenPlaceholder')}
            value={token}
            error={errorKey && lang.withRegular(errorKey)}
            autoComplete="off"
            onChange={handleTokenChange}
          />
          <p className="note bot-api-note">{lang('LoginBotTokenApiCredentialsNote')}</p>
          <InputText
            id="sign-in-bot-api-id"
            label={lang('LoginBotTokenApiIdPlaceholder')}
            value={apiId}
            inputMode="numeric"
            autoComplete="off"
            onChange={handleApiIdChange}
          />
          <InputText
            id="sign-in-bot-api-hash"
            label={lang('LoginBotTokenApiHashPlaceholder')}
            value={apiHash}
            autoComplete="off"
            onChange={handleApiHashChange}
          />
          <a
            className="bot-api-link"
            href="https://my.telegram.org/apps"
            target="_blank"
            rel="noopener noreferrer"
          >
            {lang('LoginBotTokenApiCredentialsLink')}
          </a>
          {canSubmit && (
            isAuthReady ? (
              <Button
                className="auth-button"
                type="submit"
                ripple
                isLoading={authIsLoading}
              >
                {lang('LoginNext')}
              </Button>
            ) : (
              <Loading />
            )
          )}
        </form>
      </div>
    </div>
  );
};

export default memo(withGlobal(
  (global): Complete<StateProps> => ({
    auth: global.auth,
  }),
)(AuthBotToken));
