<script lang="ts">
  import { t } from "#web/i18n.svelte.ts";
  import Icon from "./Icon.svelte";
</script>

<div class="note warn" data-testid="experimental-warning">
  <Icon name="alert" />
  <strong>{t("exp_title")}</strong>
  <span>{t("exp_body")}</span>
</div>
